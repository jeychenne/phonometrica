// Phonometrica — dialog for the "Extract layers..." annotation action.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Lets the user pick which layers of an annotation to extract into a new annotation, choose the output path, and
// (optionally) override the on-disk format.

#ifndef PHONOMETRICA_EXTRACT_LAYERS_DIALOG_HPP
#define PHONOMETRICA_EXTRACT_LAYERS_DIALOG_HPP

#include <vector>
#include <QDialog>
#include <QListWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <phon/application/annotation.hpp>

namespace phonometrica {

class ExtractLayersDialog final : public QDialog
{
	Q_OBJECT

public:

	// `source` must already be loaded (open()d) by the caller so that its
	// layer list is available.
	ExtractLayersDialog(QWidget *parent, Annotation &source);

	// Tick only the given layers (0-based), instead of all of them.
	void checkOnly(const std::vector<intptr_t> &layers);

	// 0-based layer indices selected by the user, in display order. Empty if
	// nothing is selected.
	std::vector<intptr_t> selectedLayers() const;

	// Absolute output path chosen by the user. Empty if no path was given.
	String outputPath() const;

	// Annotation::Type::Native or ::TextGrid; never Undefined (the dialog
	// resolves Undefined to the source's format at construction time).
	Annotation::Type outputFormat() const;

private slots:

	void onBrowse();
	void onFormatChanged(int index);
	void onSelectionChanged();

private:

	void refreshOkEnabled();
	void rebuildSuggestedPath();

	Annotation &m_source;
	String m_source_dir;
	String m_source_stem;

	QListWidget *m_layers_list;
	QLineEdit   *m_path_edit;
	QPushButton *m_browse_button;
	QComboBox   *m_format_combo;
	QPushButton *m_ok_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_EXTRACT_LAYERS_DIALOG_HPP
