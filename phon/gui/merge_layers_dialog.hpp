// Phonometrica — dialog to merge two layers of an annotation into a new layer (see merge_layers in annotation_ops).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_MERGE_LAYERS_DIALOG_HPP
#define PHONOMETRICA_MERGE_LAYERS_DIALOG_HPP

#include <QDialog>
#include <phon/application/annotation.hpp>
#include <phon/application/annotation_ops.hpp>

class QComboBox;
class QLineEdit;
class QRadioButton;
class QLabel;
class QPushButton;
class QGroupBox;

namespace phonometrica {

class MergeLayersDialog final : public QDialog
{
	Q_OBJECT

public:

	// `first` is the 0-based index of the layer to preselect as the first layer, or -1.
	MergeLayersDialog(QWidget *parent, const Annotation &annot, intptr_t first = -1);

	// 0-based indices of the layers to merge (valid after exec() returns Accepted).
	intptr_t firstLayer() const;
	intptr_t secondLayer() const;

	String layerName() const;
	LayerMergeMode mode() const;
	String separator() const;

	void accept() override;

private:

	void updateState();

	const Annotation &m_annot;
	QComboBox *m_first_combo;
	QComboBox *m_second_combo;
	QLineEdit *m_name_edit;
	QGroupBox *m_overlap_box;
	QRadioButton *m_split_radio;
	QRadioButton *m_fuse_radio;
	QLineEdit *m_separator_edit;
	QLabel *m_problem_label;
	QPushButton *m_ok_button;

	// The name was suggested by the dialog (and follows the chosen layers) rather than typed by the user.
	bool m_suggested_name = true;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MERGE_LAYERS_DIALOG_HPP
