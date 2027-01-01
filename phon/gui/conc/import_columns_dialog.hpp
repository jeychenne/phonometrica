// Phonometrica — dialog to import columns from a CSV file into a concordance, by ID, by line or by key lookup.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The dialog previews the file, lets the user choose the separator, the key columns, the columns to import (and their
// names) and how to handle missing values, and reports how many rows will be matched before importing.

#ifndef PHONOMETRICA_IMPORT_COLUMNS_DIALOG_HPP
#define PHONOMETRICA_IMPORT_COLUMNS_DIALOG_HPP

#include <QDialog>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QTableWidget>
#include <phon/application/conc/column_import.hpp>

namespace phonometrica {

class ImportColumnsDialog final : public QDialog
{
	Q_OBJECT

public:

	ImportColumnsDialog(Handle<Concordance> conc, ColumnImportMode mode, QWidget *parent = nullptr);

	/// Number of columns appended to the concordance (valid once the dialog has been accepted).
	int importedColumnCount() const { return m_imported_count; }

	/// Imports the columns; the dialog stays open (with an error message) if the import fails.
	void accept() override;

private:

	void browse();
	void loadFile(const QString &path);
	void showFormat();
	void reparse();
	void populateFromCsv();
	void updatePreview();
	void updateStatus();
	void onCsvKeyChanged();
	void setAllChecked(bool checked);

	QString separator() const;
	ColumnImportOptions options() const;
	QString uniqueColumnName(const QString &name, const QStringList &taken) const;

	Handle<Concordance> m_conc;
	ColumnImportMode m_mode;

	bool m_xlsx = false;     // the file is an XLSX file: m_text is not used
	String m_text;           // raw contents of a text file
	CsvTable m_csv;
	bool m_csv_valid = false;
	QString m_read_error;    // why the file could not be read or parsed
	QString m_notes;         // about an XLSX file: formulas without a value, hidden rows...
	QString m_loaded_path;   // path of the file last loaded (or attempted)
	int m_previous_csv_key = -1;
	int m_imported_count = 0;

	QLineEdit *m_path_edit = nullptr;
	QLabel *m_sep_label = nullptr;
	QComboBox *m_sep_combo = nullptr;
	QLineEdit *m_sep_edit = nullptr;
	QLabel *m_sheet_label = nullptr;
	QComboBox *m_sheet_combo = nullptr;
	QCheckBox *m_header_check = nullptr;
	QTableWidget *m_preview = nullptr;

	QComboBox *m_conc_key_combo = nullptr;
	QComboBox *m_csv_key_combo = nullptr;
	QCheckBox *m_ignore_case_check = nullptr;

	QListWidget *m_column_list = nullptr;

	QComboBox *m_missing_combo = nullptr;
	QLineEdit *m_custom_edit = nullptr;

	QLabel *m_status_label = nullptr;
	QDialogButtonBox *m_buttons = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_IMPORT_COLUMNS_DIALOG_HPP
