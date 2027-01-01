// Phonometrica — dialog for converting a numeric column to a text column.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The user specifies a template string where '%' is replaced by the cell value, allowing optional prefixes/suffixes
// (e.g. "Subject %" -> "Subject 308").

#ifndef PHONOMETRICA_CONVERT_TO_TEXT_DIALOG_HPP
#define PHONOMETRICA_CONVERT_TO_TEXT_DIALOG_HPP

#include <QDialog>
#include <QLineEdit>
#include <QTableWidget>
#include <QDialogButtonBox>

namespace phonometrica {

class ConvertToTextDialog final : public QDialog
{
	Q_OBJECT

public:

	/// @param column_name  Display name of the source column.
	/// @param samples      First few cell values (already formatted as strings via get_cell).
	ConvertToTextDialog(const QString &column_name, const QStringList &samples, QWidget *parent = nullptr);

	/// The template entered by the user (with '%' as placeholder).
	QString templateString() const;

	/// The name chosen for the new column.
	QString newColumnName() const;

	/// Apply the template to a single cell value.
	static QString applyTemplate(const QString &tmpl, const QString &value);

private:

	void updatePreview();

	QLineEdit *m_template_edit = nullptr;
	QLineEdit *m_name_edit = nullptr;
	QTableWidget *m_preview = nullptr;
	QDialogButtonBox *m_buttons = nullptr;

	QStringList m_samples;
	QString m_column_name;
	bool m_auto_name = true;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONVERT_TO_TEXT_DIALOG_HPP
