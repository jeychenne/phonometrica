/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: dialog that shows the agreement between two layers of an annotation (see layer_agreement.hpp): the events  *
 * found in both layers, Cohen's kappa on their labels, and the differences between their boundaries. The results are  *
 * updated at each change of the settings. The dialog is accepted if the user asks for a concordance of the            *
 * disagreements, which the caller builds.                                                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_COMPARE_LAYERS_DIALOG_HPP
#define PHONOMETRICA_COMPARE_LAYERS_DIALOG_HPP

#include <vector>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextBrowser>
#include <phon/application/annotation.hpp>
#include <phon/application/layer_agreement.hpp>
#include <phon/application/protocol.hpp>

namespace phonometrica {

class CompareLayersDialog final : public QDialog
{
	Q_OBJECT

public:

	// `layer` (0-based) is the first layer at first. The annotation must satisfy canCompare().
	CompareLayersDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer);

	// Whether the annotation has two layers of the same type.
	static bool canCompare(const Annotation &annot);

	// The layers that are compared (0-based).
	intptr_t firstLayer() const;
	intptr_t secondLayer() const;

	// The result for the current settings.
	const LayerAgreement &agreement() const { return m_agreement; }

	// The disagreements that the user wants in the concordance.
	DisagreementOptions disagreementOptions() const;

	// Use `protocol` (added to the list if it is not there already, by its file), or none if it is null.
	void selectProtocol(AutoProtocol protocol, const QString &label = QString());

	// The results as text, as copied to the clipboard.
	QString resultsAsText() const;

	// Up to this number of labels, the confusion table is shown; beyond it, only the pairs of labels that differ.
	static constexpr intptr_t MAX_TABLE_SIZE = 30;

	// At most this many pairs of labels are listed.
	static constexpr int MAX_LISTED = 500;

private:

	int addProtocol(AutoProtocol protocol, const QString &label);

	int findProtocol(const String &path) const;

	AutoProtocol protocol() const;

	void browse();

	// Offer the layers of the same type as the first one.
	void updateSecondLayer();

	void compare();

	// Show the confusions of the whole label or of the chosen field.
	void showConfusions();

	// Count the rows of the concordance.
	void updateConcordance();

	QString resultsAsHtml() const;

	Handle<Annotation> m_annot;
	std::vector<AutoProtocol> m_protocols; // m_protocol_combo has these after its first item (none)
	LayerAgreement m_agreement;
	bool m_valid = false; // false if the layers could not be compared

	QComboBox *m_first_combo;
	QComboBox *m_second_combo;
	QComboBox *m_pairing_combo;
	QComboBox *m_protocol_combo;
	QSpinBox *m_tolerance_box;
	QLabel *m_tolerance_label;
	QLabel *m_problem_label;
	QTextBrowser *m_results;
	QComboBox *m_field_combo;
	QLabel *m_confusion_label;
	QTableWidget *m_confusion_table;
	QCheckBox *m_labels_check;
	QCheckBox *m_unpaired_check;
	QCheckBox *m_boundaries_check;
	QSpinBox *m_threshold_box;
	QLabel *m_count_label;
	QPushButton *m_copy_button;
	QPushButton *m_concordance_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_COMPARE_LAYERS_DIALOG_HPP
