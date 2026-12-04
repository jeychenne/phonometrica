/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: "Fill intervals from text" dialog of the annotation editor: choose a text file and which intervals of a    *
 * layer receive its lines (one line per interval), check the counts and a preview, then fill.                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FILL_LAYER_DIALOG_HPP
#define PHONOMETRICA_FILL_LAYER_DIALOG_HPP

#include <functional>
#include <QDialog>
#include <QLineEdit>
#include <QCheckBox>
#include <QRadioButton>
#include <QLabel>
#include <QTableWidget>
#include <QPushButton>
#include <phon/application/annotation_data.hpp>
#include <phon/application/layer_fill.hpp>

namespace phonometrica {

class FillLayerDialog final : public QDialog
{
	Q_OBJECT

public:

	// Called with an interval's start and end time when the user double-clicks a preview row.
	using ShowInterval = std::function<void(double start, double end)>;

	// `layer` must outlive the dialog. `text_file` preselects a file (otherwise the last one
	// used is restored).
	FillLayerDialog(QWidget *parent, const Layer &layer, const QString &text_file, ShowInterval show);

	// After exec() returns Accepted: the events to fill (0-based) and their new texts.
	const Array<intptr_t> &eventIndices() const { return m_fill_indices; }
	const Array<String> &texts() const { return m_fill_texts; }

private:

	void onBrowse();
	void reloadText();
	void updatePreview();
	layer_fill::Target target() const;
	String targetLabel() const;

	const Layer &m_layer;
	ShowInterval m_show;

	QLineEdit *m_file_edit;
	QCheckBox *m_skip_empty_check;
	QRadioButton *m_labelled_radio;
	QRadioButton *m_all_except_radio;
	QRadioButton *m_empty_radio;
	QLineEdit *m_labelled_edit;
	QLineEdit *m_all_except_edit;
	QLabel *m_count_label;
	QTableWidget *m_table;
	QPushButton *m_fill_button;

	Array<String> m_lines;
	QString m_read_error;
	Array<intptr_t> m_targets;

	Array<intptr_t> m_fill_indices;
	Array<String> m_fill_texts;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FILL_LAYER_DIALOG_HPP
