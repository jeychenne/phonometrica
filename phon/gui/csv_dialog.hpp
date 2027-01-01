// Phonometrica — dialog for choosing a CSV file and separator for metadata import/export.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_CSV_DIALOG_HPP
#define PHONOMETRICA_CSV_DIALOG_HPP

#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QFormLayout>
#include <phon/string.hpp>

namespace phonometrica {

// Asks for a text file or an XLSX file, then for the separator of the former or the sheet of the latter.
class CsvDialog : public QDialog
{
	Q_OBJECT

public:

	// If read is true, the dialog asks for an existing file to open.
	// If read is false, the dialog asks for a file path to save to.
	// `base` is the name suggested for a new file, without extension.
	CsvDialog(const QString &title, bool read, QWidget *parent = nullptr, const QString &base = QString());

	String filePath() const;
	String separator() const;

	// Sheet to read, or an empty string for a text file.
	String sheet() const;

	void accept() override;

private:

	// Show the choice that applies to the file.
	void updateFormat();

	// Read the list of the sheets if the file has changed. Returns false, after a message, if it cannot be read.
	bool readSheets();

	QLineEdit *m_path_edit;
	QFormLayout *m_form;
	QComboBox *m_sep_combo;
	QComboBox *m_sheet_combo;
	bool m_read;
	QString m_sheet_path;      // the file whose sheets are listed
	QString m_confirmed_path;  // chosen in the file dialog, which asks before replacing a file
};

} // namespace phonometrica

#endif // PHONOMETRICA_CSV_DIALOG_HPP
