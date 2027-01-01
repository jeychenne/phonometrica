// Phonometrica — dialog for building and executing protocol-based queries on annotations.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The protocol defines a set of search fields with checkboxes; the user's checkbox selections are translated into a
// regex pattern that is passed as a single search constraint.

#ifndef PHONOMETRICA_PROTOCOL_QUERY_EDITOR_HPP
#define PHONOMETRICA_PROTOCOL_QUERY_EDITOR_HPP

#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QRadioButton>
#include <QSpinBox>
#include <QCheckBox>
#include <QListWidget>
#include <QPushButton>
#include <phon/application/conc/query.hpp>
#include <phon/application/protocol.hpp>
#include <phon/gui/conc/field_widget.hpp>
#include <phon/gui/conc/property_widget.hpp>

namespace phonometrica {

class QueryScriptSection;

class ProtocolQueryEditor : public QDialog
{
	Q_OBJECT

public:

	// For each field of the protocol, which of its values are checked (FieldWidget::checkedValues).
	using FieldSelection = QList<QList<bool>>;

	explicit ProtocolQueryEditor(AutoProtocol protocol, QWidget *parent = nullptr);

	// Edit a query that was made with this protocol's form (Edit last query, or a saved query): its name, file
	// filters and context, and the values that were checked in the protocol's fields (Query::protocol_source).
	ProtocolQueryEditor(AutoProtocol protocol, Handle<Query> query, QWidget *parent = nullptr);

	Handle<Query> query() const { return m_query; }

	AutoProtocol protocol() const { return m_protocol; }

	// The values checked in each field, to open the editor again as the user left it.
	FieldSelection fieldSelection() const;

	Handle<Concordance> concordance() const { return m_concordance; }

private slots:

	void onExecute();
	void onSave();
	void onSaveAs();

private:

	void setupUi();

	QWidget *createSearchPanel();
	QWidget *createContextPanel();
	QWidget *createFileSelector();
	QWidget *createMetadataPanel();
	QWidget *createButtonPanel();

	// Show the name, file filters, context and checked values of m_query.
	void loadQuery();

	// Build the query from the current UI state.
	void parseQuery();

	// Assemble the regex pattern from field widgets.
	String buildPattern() const;

	AutoProtocol m_protocol;
	Handle<Query> m_query;
	Handle<Concordance> m_concordance;

	// Header
	QLineEdit *m_name_edit = nullptr;

	// Description filter
	QComboBox *m_desc_op_combo = nullptr;
	QLineEdit *m_desc_edit = nullptr;

	// Protocol fields
	QList<FieldWidget*> m_fields;

	// When checked, after the query executes the protocol is applied to the target
	// column of the resulting concordance, appending one aux column per protocol field
	// with raw codes translated to human-readable labels. Defaults to checked; state is
	// persisted in Settings under ("concordance", "split_protocol_fields").
	QCheckBox *m_split_fields = nullptr;

	// Context
	QRadioButton *m_ctx_none = nullptr;
	QRadioButton *m_ctx_labels = nullptr;
	QRadioButton *m_ctx_kwic = nullptr;
	QRadioButton *m_ctx_event = nullptr;
	QSpinBox *m_ctx_length = nullptr;
	QSpinBox *m_ref_constraint = nullptr;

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

#endif // PHONOMETRICA_PROTOCOL_QUERY_EDITOR_HPP
