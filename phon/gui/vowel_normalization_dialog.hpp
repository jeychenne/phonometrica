// Phonometrica — dialog for vowel normalization.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The user selects a method, formant columns, a speaker column, and (for Watt & Fabricius) a vowel column with
// point-vowel label mappings.

#ifndef PHONOMETRICA_VOWEL_NORMALIZATION_DIALOG_HPP
#define PHONOMETRICA_VOWEL_NORMALIZATION_DIALOG_HPP

#include <QDialog>
#include <QComboBox>
#include <QLineEdit>
#include <phon/application/vowel_normalizer.hpp>
#include <phon/gui/checkable_combo_box.hpp>

class QWidget;
class QGroupBox;
class QPushButton;

namespace phonometrica {

class VowelNormalizationDialog final : public QDialog
{
	Q_OBJECT

public:

	/// @param numericColumns   Display names of numeric columns.
	/// @param numericIndices   Corresponding 0-based column indices.
	/// @param textColumns      Display names of text/factor columns.
	/// @param textIndices      Corresponding 0-based column indices.
	/// @param vowelLevels      For each text column index in textIndices, the unique levels (for W&F point-vowel mapping).
	VowelNormalizationDialog(const QStringList &numericColumns, const QVector<int> &numericIndices,
	                         const QStringList &textColumns, const QVector<int> &textIndices,
	                         const QVector<QStringList> &vowelLevels,
	                         QWidget *parent = nullptr);

	// Results (valid after accept).
	VowelNormMethod selectedMethod() const;
	QVector<int> selectedFormantColumns() const;   // 0-based dataset column indices
	int speakerColumn() const;                     // 0-based dataset column index
	int vowelColumn() const;                       // 0-based dataset column index, -1 for none (never with W&F)
	QString labelI() const;
	QString labelA() const;
	QStringList outputColumnNames() const;

private slots:

	void onMethodChanged(int index);
	void onVowelColumnChanged(int index);

private:

	void setupUi(const QStringList &numericColumns, const QStringList &textColumns);
	void updateOutputNames();

	QComboBox *m_method_combo = nullptr;
	CheckableComboBox *m_formant_combo = nullptr;
	QComboBox *m_speaker_combo = nullptr;
	QComboBox *m_vowel_combo = nullptr;   // the first item is "(none)", then the text columns

	// Watt & Fabricius sub-panel.
	QGroupBox *m_wf_group = nullptr;
	QComboBox *m_label_i_combo = nullptr;
	QComboBox *m_label_a_combo = nullptr;

	QLineEdit *m_suffix_edit = nullptr;
	QLineEdit *m_preview_edit = nullptr;
	QPushButton *m_ok_button = nullptr;

	QStringList m_numeric_names;
	QVector<int> m_numeric_indices;
	QStringList m_text_names;
	QVector<int> m_text_indices;
	QVector<QStringList> m_vowel_levels;
};

} // namespace phonometrica

#endif // PHONOMETRICA_VOWEL_NORMALIZATION_DIALOG_HPP
