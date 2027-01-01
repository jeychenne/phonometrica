// Phonometrica — dialog for building, editing, saving, and executing text queries on annotations.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The editor provides search constraints, metadata filters, file selection, and context options.

#ifndef PHONOMETRICA_QUERY_EDITOR_HPP
#define PHONOMETRICA_QUERY_EDITOR_HPP

#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QRadioButton>
#include <QCheckBox>
#include <QSpinBox>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <phon/application/conc/query.hpp>
#include <phon/gui/conc/constraint_list_widget.hpp>
#include <phon/gui/conc/property_widget.hpp>

namespace phonometrica {

class QueryScriptSection;

class QueryEditor : public QDialog
{
	Q_OBJECT

public:

	// Create a new query from scratch.
	explicit QueryEditor(QWidget *parent = nullptr);

	// Edit an existing query.
	explicit QueryEditor(Handle<Query> query, QWidget *parent = nullptr);

	// Returns the query object (populated after accept()).
	Handle<Query> query() const { return m_query; }

	// Returns the concordance resulting from execution (null if not executed).
	Handle<Concordance> concordance() const { return m_concordance; }

private slots:

	void onExecute();
	void onSave();
	void onSaveAs();

private:

	void setupUi();

	QWidget *createSearchPanel();
	QWidget *createContextPanel();
	QWidget *createMetadataPanel();
	QWidget *createFileSelector();
	QWidget *createButtonPanel();

	// Build the query from the current UI state.
	void parseQuery();

	// Validate that the query has at least one non-empty search field.
	bool validateQuery();

	// Load values from m_query into the UI (for re-editing).
	void loadQuery();

	Handle<Query> m_query;
	Handle<Concordance> m_concordance;

	// Header
	QLineEdit *m_name_edit = nullptr;

	// Description filter
	QComboBox *m_desc_op_combo = nullptr;
	QLineEdit *m_desc_edit = nullptr;

	// Constraints
	ConstraintListWidget *m_constraints = nullptr;

	// Context
	QRadioButton *m_ctx_none = nullptr;
	QRadioButton *m_ctx_labels = nullptr;
	QRadioButton *m_ctx_kwic = nullptr;
	QRadioButton *m_ctx_event = nullptr;
	QSpinBox *m_ctx_length = nullptr;
	QSpinBox *m_ref_constraint = nullptr;

	// Duration checkbox
	QCheckBox *m_duration_check = nullptr;
	QRadioButton *m_duration_s = nullptr;
	QRadioButton *m_duration_ms = nullptr;

	// File selection
	QListWidget *m_file_list = nullptr;

	// Properties
	Array<PropertyWidget*> m_properties;

	// Buttons
	// Script run after the search
	QueryScriptSection *m_script_section = nullptr;

	QPushButton *m_save_btn = nullptr;
	QPushButton *m_save_as_btn = nullptr;

	static int s_query_id;
};

} // namespace phonometrica

#endif // PHONOMETRICA_QUERY_EDITOR_HPP
