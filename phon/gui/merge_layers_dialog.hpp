/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 11/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: dialog to merge two layers of an annotation into a new layer (see merge_layers in annotation_ops).         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
