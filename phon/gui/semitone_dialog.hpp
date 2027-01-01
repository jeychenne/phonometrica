// Phonometrica — dialog that converts pitch columns to semitones, with the same reference for all, one for each group
// (for example women and men) or the median of each speaker.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SEMITONE_DIALOG_HPP
#define PHONOMETRICA_SEMITONE_DIALOG_HPP

#include <vector>
#include <QDialog>
#include <phon/application/semitone_columns.hpp>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace phonometrica {

class CheckableComboBox;

class SemitoneDialog final : public QDialog
{
	Q_OBJECT

public:

	/// The dialog offers the columns of `table`, a dataset or a concordance.
	explicit SemitoneDialog(const DataTable &table, QWidget *parent = nullptr);

	// Results (valid after accept), for add_semitone_columns().
	std::vector<intptr_t> columns() const;
	std::vector<intptr_t> groups() const;   // empty with the same reference for all
	SemitoneReference reference() const;
	String suffix() const;

	/// Whether the table has at least one numeric column.
	bool hasNumericColumns() const { return !m_numeric_columns.empty(); }

private:

	void setupUi();
	void updateReference();   // shows the fields of the chosen kind of reference
	void loadLevels();        // fills the table of the groups
	void updateOutputNames();
	SemitoneReference::Kind kind() const;

	const DataTable &m_table;

	std::vector<intptr_t> m_numeric_columns, m_group_columns;
	QStringList m_numeric_names, m_group_names;

	CheckableComboBox *m_column_combo = nullptr;
	QComboBox *m_kind_combo = nullptr;
	QLabel *m_value_label = nullptr, *m_group_label = nullptr;
	QDoubleSpinBox *m_value_spin = nullptr;
	QComboBox *m_group_combo = nullptr;
	QTableWidget *m_level_table = nullptr;
	QLabel *m_hint = nullptr;
	QLineEdit *m_suffix_edit = nullptr;
	QLabel *m_preview = nullptr;
	QPushButton *m_ok_button = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SEMITONE_DIALOG_HPP
