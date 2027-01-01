// Phonometrica — dialog for computing a numeric column from a formula over one to nine numeric columns, bound to the
// variables x, y, z (or x1 ... x9).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Provides the column bindings, a formula input field with live preview, a column name field with auto-generation, and
// a help summary of available functions.

#ifndef PHONOMETRICA_TRANSFORM_DIALOG_HPP
#define PHONOMETRICA_TRANSFORM_DIALOG_HPP

#include <QDialog>
#include <QLineEdit>
#include <QTableWidget>
#include <QLabel>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QPushButton>
#include <QVector>
#include <optional>
#include <phon/application/column_formula.hpp>

namespace phonometrica {

class TransformDialog final : public QDialog
{
	Q_OBJECT

public:

	/// @param column_names  Names of the numeric columns that can be bound to a variable.
	/// @param samples       First few values of each of these columns (for the live preview), in the same order.
	/// @param bound         Columns bound to x, y, z... when the dialog opens (indices into column_names; at least one).
	TransformDialog(const QStringList &column_names, const QVector<QVector<double>> &samples, const QList<int> &bound,
	                QWidget *parent = nullptr);

	/// The formula entered by the user.
	QString formula() const;

	/// The name chosen for the new column.
	QString newColumnName() const;

	/// The columns bound to x1, x2... (indices into column_names).
	QList<int> boundColumns() const { return m_bound; }

private:

	void rebuildBindings();
	void rebuildPreview();
	void updatePreview();
	QString variableName(int k) const;

	QGridLayout *m_binding_grid = nullptr;
	QPushButton *m_add_button = nullptr;
	QLineEdit *m_formula_edit = nullptr;
	QLineEdit *m_name_edit = nullptr;
	QTableWidget *m_preview = nullptr;
	QLabel *m_variables_label = nullptr;
	QLabel *m_error_label = nullptr;
	QLabel *m_unused_label = nullptr;
	QDialogButtonBox *m_buttons = nullptr;

	QStringList m_column_names;
	QVector<QVector<double>> m_samples;
	QList<int> m_bound;
	int m_sample_count = 0;
	bool m_auto_name = true;
};

/// Let the user write a formula over the numeric columns of `table` (a dataset or a concordance) in a TransformDialog,
/// and add the resulting column at the end of the table. `initial` has the indices of the columns of the table that are
/// bound to x, y, z... when the dialog opens. Returns nothing if no column was added (the user cancelled, or an error was
/// reported). The views of the table are not updated: this is up to the caller, which then calls reportMissingResults().
std::optional<FormulaColumnResult> addFormulaColumn(DataTable &table, const QList<int> &initial, QWidget *parent);

/// Tell the user how many results of the formula are missing although their inputs are not, if there are any.
void reportMissingResults(const FormulaColumnResult &result, QWidget *parent);

} // namespace phonometrica

#endif // PHONOMETRICA_TRANSFORM_DIALOG_HPP
