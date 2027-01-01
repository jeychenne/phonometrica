// Phonometrica — dialog for recoding the levels of a categorical (text) column.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Displays a two-column table where the left column shows the original values (read-only) and the right column shows
// the new values (editable, defaulting to the original). The result is used to create a new column with remapped
// values.

#ifndef PHONOMETRICA_RECODE_DIALOG_HPP
#define PHONOMETRICA_RECODE_DIALOG_HPP

#include <QDialog>
#include <QTableWidget>
#include <QLineEdit>

namespace phonometrica {

class RecodeDialog final : public QDialog
{
	Q_OBJECT

public:

	/// @param column_name  Display name of the column being recoded.
	/// @param levels       Unique values in the column (sorted).
	RecodeDialog(const QString &column_name, const QStringList &levels, QWidget *parent = nullptr);

	/// Name chosen for the new column.
	QString newColumnName() const;

	/// Mapping from original value to new value.
	/// Keys are all original levels; values are the (possibly edited) new labels.
	QMap<QString, QString> mapping() const;

private:

	QTableWidget *m_table = nullptr;
	QLineEdit *m_name_edit = nullptr;
	QStringList m_levels;
};

} // namespace phonometrica

#endif // PHONOMETRICA_RECODE_DIALOG_HPP
