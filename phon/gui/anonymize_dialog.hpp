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
 * Created: 10/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the Anonymize dialog, which hides parts of recordings (names, places...) by writing a copy of the sound in *
 * which they are silenced, replaced by a tone or a formula, or low-pass filtered, and a copy of its annotation bound  *
 * to the new sound, whose labels in those parts can be replaced. The parts are the selection of a sound or annotation *
 * view, or the intervals of a layer whose label matches, in one annotation or in a batch of annotations. The sources  *
 * are not modified. The work itself is anonymize_sound() and anonymize_annotation() (annotation_ops).                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ANONYMIZE_DIALOG_HPP
#define PHONOMETRICA_ANONYMIZE_DIALOG_HPP

#include <vector>
#include <QDialog>
#include <phon/application/annotation_ops.hpp>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QTimer;

namespace phonometrica {

// A sound to anonymize, and its annotation if it has one.
struct AnonymizeItem
{
	Handle<Sound> sound;
	Handle<Annotation> annotation;
};


class AnonymizeDialog final : public QDialog
{
	Q_OBJECT

public:

	// One sound, from a view: its annotation may be null. `selection` is the time span selected in the view (empty
	// if there is none), `layer` the focused layer (0-based, -1 if none), offered first.
	AnonymizeDialog(QWidget *parent, AnonymizeItem item, TimeSpan selection, intptr_t layer);

	// Several annotations, each bound to a sound: the user can untick some of them.
	AnonymizeDialog(QWidget *parent, std::vector<AnonymizeItem> items);

	// The items that are ticked.
	std::vector<AnonymizeItem> items() const;

	// Whether the parts to anonymize are the selection, rather than labelled intervals.
	bool useSelection() const;

	// The parts of `item` to anonymize. When they come from a layer, `layer` receives its index (-1 otherwise).
	// Empty with a reason in `problem` if there are none.
	std::vector<TimeSpan> spans(const AnonymizeItem &item, intptr_t *layer, QString *problem) const;

	AnonymizationSpec spec() const;

	// Whether to write a copy of the annotation (when the item has one), and what to do with its labels.
	bool writeAnnotation() const;
	LabelMasking masking() const;
	String replacement() const;

	// Added to the name of the sources to name the copies, e.g. "_anon".
	String suffix() const;

	// Format of the copy of `sound`: the one chosen, or the source's own if it can be written (WAV otherwise).
	Sound::Format outputFormat(const Sound &sound) const;

	// Where the copies go.
	String soundOutputPath(const Sound &sound) const;
	String annotationOutputPath(const Annotation &annot) const;

private:

	void build(TimeSpan selection, intptr_t layer);
	void buildFileSection(class QVBoxLayout *layout);
	void buildPartSection(class QVBoxLayout *layout, TimeSpan selection, intptr_t layer);
	void buildMethodSection(class QVBoxLayout *layout);
	void buildAnnotationSection(class QVBoxLayout *layout);
	void buildOutputSection(class QVBoxLayout *layout);

	void onMethodChanged();
	void refresh();
	void countParts();
	void rememberSettings() const;

	bool isBatch() const { return m_batch; }
	bool hasAnnotations() const;
	LabelMatch labelMatch() const;
	intptr_t layerIndex(const Annotation &annot) const;

	std::vector<AnonymizeItem> m_items;
	bool m_batch = false;
	TimeSpan m_selection;

	QListWidget *m_file_list = nullptr;

	QRadioButton *m_selection_radio = nullptr;
	QRadioButton *m_layer_radio = nullptr;
	QComboBox *m_layer_combo = nullptr;
	QComboBox *m_match_combo = nullptr;
	QLineEdit *m_pattern_edit = nullptr;
	QLabel *m_parts_label = nullptr;
	QTimer *m_count_timer = nullptr;
	bool m_parts_found = false;
	QString m_parts_error;

	QComboBox *m_method_combo = nullptr;
	QFormLayout *m_method_form = nullptr;
	QDoubleSpinBox *m_frequency_spin = nullptr;
	QDoubleSpinBox *m_level_spin = nullptr;
	QLineEdit *m_formula_edit = nullptr;
	QLabel *m_formula_help = nullptr;
	QDoubleSpinBox *m_cutoff_spin = nullptr;
	QDoubleSpinBox *m_ramp_spin = nullptr;
	QLabel *m_method_info = nullptr;

	QGroupBox *m_annotation_group = nullptr;
	QComboBox *m_masking_combo = nullptr;
	QLineEdit *m_replacement_edit = nullptr;

	QLineEdit *m_suffix_edit = nullptr;
	QComboBox *m_format_combo = nullptr;
	QLabel *m_names_label = nullptr;

	QLabel *m_error = nullptr;
	QPushButton *m_ok_button = nullptr;
};


// Show the Anonymize dialog for the sound of a view (see the first constructor of AnonymizeDialog), write the copies
// in the background with a progress dialog, and add them to the project next to their sources. Returns the number of
// sounds written.
int anonymizeFromView(QWidget *parent, const Handle<Sound> &sound, const Handle<Annotation> &annotation,
                      TimeSpan selection, intptr_t layer);

// The same for several annotations bound to a sound; if `annotations` is empty, every such annotation of the
// project is offered.
int anonymizeAnnotations(QWidget *parent, std::vector<Handle<Annotation>> annotations);

} // namespace phonometrica

#endif // PHONOMETRICA_ANONYMIZE_DIALOG_HPP
