// Phonometrica — settings for "Phonetize transcription": convert an orthographic layer into a phonemic one (IPA), with
// a pronunciation dictionary or espeak-ng (Phonetizer).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// With an annotation, the user picks one of its interval layers; without one (batch mode, from the Speech menu), the
// user picks annotations of the project and the name of the layer to convert in each. The dictionaries and the language
// are shared with "Align transcription".

#ifndef PHONOMETRICA_PHONETIZE_DIALOG_HPP
#define PHONOMETRICA_PHONETIZE_DIALOG_HPP

#include <QDialog>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <phon/application/annotation.hpp>
#include <phon/application/phonetizer.hpp>

namespace phonometrica {

class DictionaryField;

class PhonetizeDialog final : public QDialog
{
	Q_OBJECT

public:

	// With `annot`, convert one of its layers (`layer` is the 0-based index to preselect, or -1). Without it, choose
	// annotations from the project.
	PhonetizeDialog(QWidget *parent, Handle<Annotation> annot = {}, intptr_t layer = -1);

	Phonetizer::Options options() const;

	// Single mode: 0-based index of the source layer.
	intptr_t sourceLayer() const;

	// Batch mode: the chosen annotations and the name of the layer to convert in each.
	Array<Handle<Annotation>> selectedAnnotations() const;

	// Batch mode: tick only the given annotations in the list.
	void preselectAnnotations(const Array<Handle<Annotation>> &annots);
	String sourceLayerName() const;
	bool saveAnnotations() const;

	void accept() override;

private:

	void updateInput();
	bool usesLanguage() const;
	void saveSettings() const;

	Handle<Annotation> m_annot;
	Array<Handle<Annotation>> m_candidates;
	std::vector<intptr_t> m_layer_indices;

	QComboBox *m_layer_combo = nullptr;        // single mode
	QListWidget *m_annot_list = nullptr;       // batch mode
	QComboBox *m_layer_name_combo = nullptr;   // batch mode
	QCheckBox *m_save_check = nullptr;         // batch mode

	QRadioButton *m_dict_radio;
	QRadioButton *m_espeak_radio;
	QCheckBox *m_espeak_missing_check;
	QComboBox *m_language_combo;
	DictionaryField *m_dict_field;
	QLineEdit *m_user_dict_edit;
	QLineEdit *m_output_edit;
};

// Message summarising a phonetization: intervals converted, and the words that could not be (at most 30 listed).
QString phonetizeSummary(int converted, const std::vector<String> &unknown);

} // namespace phonometrica

#endif // PHONOMETRICA_PHONETIZE_DIALOG_HPP
