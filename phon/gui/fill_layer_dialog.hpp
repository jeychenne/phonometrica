// Phonometrica — "Fill intervals from text" dialog of the annotation editor: choose a text file and which intervals of
// a layer receive its lines (one line per interval), check the counts and a preview, then fill.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
