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
 * Created: 26/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/gui/annotation_commands.hpp>
#include <phon/gui/annotation_view.hpp>

namespace phonometrica {

// ─────────────────────────────────────────────────
//  AddLayerCommand
// ─────────────────────────────────────────────────

bool AddLayerCommand::execute()
{
	return m_view->addLayer(m_index, m_name, m_has_instants);
}

void AddLayerCommand::undo()
{
	m_view->removeLayer(m_index);
}


// ─────────────────────────────────────────────────
//  RemoveLayerCommand
// ─────────────────────────────────────────────────

bool RemoveLayerCommand::execute()
{
	// Keep the whole layer, so that undo can put it back with its events.
	m_saved_layer = m_view->annotation()->layers()[m_index];

	m_view->removeLayer(m_index);
	return true;
}

void RemoveLayerCommand::undo()
{
	m_view->insertLayer(m_index, m_saved_layer);
}


// ─────────────────────────────────────────────────
//  DuplicateLayerCommand
// ─────────────────────────────────────────────────

bool DuplicateLayerCommand::execute()
{
	return m_view->duplicateLayer(m_index, m_new_index);
}

void DuplicateLayerCommand::undo()
{
	m_view->removeLayer(m_new_index);
}


// ─────────────────────────────────────────────────
//  MoveLayerCommand
// ─────────────────────────────────────────────────

bool MoveLayerCommand::execute()
{
	return m_view->moveLayer(m_from, m_to);
}

void MoveLayerCommand::undo()
{
	m_view->moveLayer(m_to, m_from);
}


// ─────────────────────────────────────────────────
//  AppendLayersCommand
// ─────────────────────────────────────────────────

bool AppendLayersCommand::execute()
{
	for (auto &layer : m_layers)
		m_view->appendLayer(layer);
	return true;
}

void AppendLayersCommand::undo()
{
	for (size_t i = 0; i < m_layers.size(); i++)
		m_view->removeLayer(m_view->annotation()->layer_count() - 1);
}


// ─────────────────────────────────────────────────
//  CompositeCommand
// ─────────────────────────────────────────────────

bool CompositeCommand::execute()
{
	for (auto &cmd : m_commands)
		cmd->execute();
	return true;
}

void CompositeCommand::undo()
{
	for (auto it = m_commands.rbegin(); it != m_commands.rend(); ++it)
		(*it)->undo();
}


// ─────────────────────────────────────────────────
//  AddAnchorCommand
// ─────────────────────────────────────────────────

bool AddAnchorCommand::execute()
{
	// Called on redo (not on first execution, which is done by LayerWidget and recorded).
	m_view->doAddAnchor(m_layer_index, m_time);
	return true;
}

void AddAnchorCommand::undo()
{
	m_view->doRemoveAnchor(m_layer_index, m_time);
}


// ─────────────────────────────────────────────────
//  RemoveAnchorCommand
// ─────────────────────────────────────────────────

bool RemoveAnchorCommand::execute()
{
	// Called on redo.
	m_view->doRemoveAnchor(m_layer_index, m_time);
	return true;
}

void RemoveAnchorCommand::undo()
{
	// Re-add the anchor and restore event texts.
	m_view->doAddAnchor(m_layer_index, m_time);

	if (m_is_instant)
	{
		// The instant was re-inserted with empty text. Restore the original text.
		m_view->doSetEventText(m_layer_index, m_time, m_left_text);
	}
	else
	{
		// add_anchor split an interval at m_time, creating two events.
		// Restore the original texts to both halves.
		m_view->doRestoreTextsAroundAnchor(m_layer_index, m_time, m_left_text, m_right_text);
	}
}


// ─────────────────────────────────────────────────
//  MoveAnchorCommand
// ─────────────────────────────────────────────────

bool MoveAnchorCommand::execute()
{
	// Called on redo.
	m_view->doMoveAnchor(m_layer_index, m_from, m_to);
	return true;
}

void MoveAnchorCommand::undo()
{
	m_view->doMoveAnchor(m_layer_index, m_to, m_from);
}


// ─────────────────────────────────────────────────
//  EditEventTextCommand
// ─────────────────────────────────────────────────

bool EditEventTextCommand::execute()
{
	// Called on redo.
	m_view->doSetEventText(m_layer_index, m_event_index, m_new_text);
	return true;
}

void EditEventTextCommand::undo()
{
	m_view->doSetEventText(m_layer_index, m_event_index, m_old_text);
}


// ─────────────────────────────────────────────────
//  RenameLayerCommand
// ─────────────────────────────────────────────────

bool RenameLayerCommand::execute()
{
	// Called on redo.
	m_view->doSetLayerLabel(m_layer_index, m_new_name);
	return true;
}

void RenameLayerCommand::undo()
{
	m_view->doSetLayerLabel(m_layer_index, m_old_name);
}


// ─────────────────────────────────────────────────
//  FillLayerCommand
// ─────────────────────────────────────────────────

bool FillLayerCommand::execute()
{
	m_view->doSetEventTexts(m_layer_index, m_event_indices, m_new_texts);
	return true;
}

void FillLayerCommand::undo()
{
	m_view->doSetEventTexts(m_layer_index, m_event_indices, m_old_texts);
}

} // namespace phonometrica
