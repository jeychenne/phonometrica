// Phonometrica — undoable commands for concordance views: row deletion, column addition, column renaming, cell editing.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_CONCORDANCE_COMMANDS_HPP
#define PHONOMETRICA_CONCORDANCE_COMMANDS_HPP

#include <vector>
#include <QString>
#include <phon/gui/command.hpp>
#include <phon/gui/conc/concordance_model.hpp>

namespace phonometrica {

class ConcordanceView;


// ─────────────────────────────────────────────────
//  DeleteMatchesCommand
// ─────────────────────────────────────────────────
// Recorded after rows have already been removed from the model.
// Stores the removed matches so undo can restore them.

class DeleteMatchesCommand : public Command
{
public:

	struct RemovedMatch
	{
		int source_row;                 // 0-based row in the source model
		Concordance::RemovedRow data;   // match + context + aux cells
	};

	DeleteMatchesCommand(ConcordanceView *view, std::vector<RemovedMatch> removed) :
		m_view(view), m_removed(std::move(removed)) {}

	bool execute() override;
	void undo() override;

	String description() const override { return "Delete rows"; }

private:

	ConcordanceView *m_view;
	std::vector<RemovedMatch> m_removed; // sorted ascending by source_row
};


// ─────────────────────────────────────────────────
//  AddConcAuxColumnCommand
// ─────────────────────────────────────────────────
// Recorded after a recode/transform/metric/import operation has appended
// `count` aux columns to the concordance. Undo removes the last `count`
// aux columns; redo puts them back.

class AddConcAuxColumnCommand : public Command
{
public:

	explicit AddConcAuxColumnCommand(ConcordanceView *view, int count = 1, String description = "Add column") :
		m_view(view), m_count(count), m_description(std::move(description)) {}

	bool execute() override;
	void undo() override;

	String description() const override { return m_description; }

private:

	ConcordanceView *m_view;
	int m_count;
	String m_description;

	// Columns saved by undo, in their original order (reused by redo).
	std::vector<Concordance::AuxColumn> m_saved_cols;
	bool m_has_saved = false;
};


// ─────────────────────────────────────────────────
//  RenameConcColumnCommand
// ─────────────────────────────────────────────────
// Wraps a header rename via the alias system.

class RenameConcColumnCommand : public Command
{
public:

	RenameConcColumnCommand(ConcordanceView *view, int section,
	                        QString old_name, QString new_name) :
		m_view(view), m_section(section),
		m_old_name(std::move(old_name)), m_new_name(std::move(new_name)) {}

	bool execute() override;
	void undo() override;

	String description() const override { return "Rename column"; }

private:

	ConcordanceView *m_view;
	int m_section;
	QString m_old_name;
	QString m_new_name;
};


// ─────────────────────────────────────────────────
//  EditCellCommand
// ─────────────────────────────────────────────────
// Recorded after ConcordanceModel::setData() has already committed a cell edit.
// Stores the old and new display text so undo/redo can round-trip via get_cell/
// set_cell. Row and column are source-model indices (not proxy-model indices).

class EditCellCommand : public Command
{
public:

	EditCellCommand(ConcordanceView *view, int row, int col,
	                QString old_text, QString new_text) :
		m_view(view), m_row(row), m_col(col),
		m_old_text(std::move(old_text)), m_new_text(std::move(new_text)) {}

	bool execute() override;
	void undo() override;

	String description() const override { return "Edit cell"; }

private:

	ConcordanceView *m_view;
	int m_row;
	int m_col;
	QString m_old_text;
	QString m_new_text;
};


} // namespace phonometrica

#endif // PHONOMETRICA_CONCORDANCE_COMMANDS_HPP
