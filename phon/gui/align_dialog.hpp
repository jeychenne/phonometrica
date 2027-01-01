// Phonometrica — settings for forced alignment ("Align transcription").
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// With an annotation, the user picks one of its interval layers; without one (batch mode, from the Speech menu), the
// user picks annotations of the project and the name of the layer to align in each. Settings are remembered between
// sessions.

#ifndef PHONOMETRICA_ALIGN_DIALOG_HPP
#define PHONOMETRICA_ALIGN_DIALOG_HPP

#include <QDialog>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QRadioButton>
#include <phon/application/annotation.hpp>
#include <phon/application/forced_aligner.hpp>

namespace phonometrica {

class DictionaryField;

class AlignDialog final : public QDialog
{
	Q_OBJECT

public:

	// With `annot`, align one of its layers (`layer` is the 0-based index to preselect, or -1). Without it, choose
	// annotations from the project.
	AlignDialog(QWidget *parent, Handle<Annotation> annot = {}, intptr_t layer = -1);

	ForcedAligner::Options options() const;

	// Single mode: 0-based index of the source layer.
	intptr_t sourceLayer() const;

	// Phonemic input: name of the orthographic layer whose words label the word layer (empty: IPA words).
	QString wordLabelsLayer() const;

	// Batch mode: the chosen annotations and the name of the layer to align in each.
	Array<Handle<Annotation>> selectedAnnotations() const;

	// Batch mode: tick only the given annotations in the list.
	void preselectAnnotations(const Array<Handle<Annotation>> &annots);
	String sourceLayerName() const;
	bool saveAnnotations() const;

	// Default location of the user dictionary (pronunciations entered for out-of-vocabulary words).
	static QString defaultUserDictionary();

	// Fill a combo box with espeak-ng's languages (item data: the language code), and select the language chosen last
	// ("align/language"), or that of the system the first time.
	static void fillLanguageCombo(QComboBox *combo);

	void accept() override;

private slots:

	void onBrowseModel();
	void onDownloadModel();
	void onBrowsePhoneMap();
	void onDictionaryChanged();
	void onInputChanged();

private:

	void saveSettings() const;
	bool usesLanguage() const;
	QString selectedWordLabels() const;

	// Single mode: the tag layers named in the dialog that the annotation lacks.
	QStringList missingTagLayers() const;
	void updateTagStatus();

	Handle<Annotation> m_annot;
	Array<Handle<Annotation>> m_candidates;

	QComboBox *m_layer_combo = nullptr;        // single mode
	QListWidget *m_annot_list = nullptr;       // batch mode
	QComboBox *m_layer_name_combo = nullptr;   // batch mode
	QCheckBox *m_save_check = nullptr;         // batch mode
	std::vector<intptr_t> m_layer_indices;

	QLineEdit *m_model_edit;
	QRadioButton *m_ortho_radio;
	QRadioButton *m_espeak_radio;
	QRadioButton *m_phones_radio;
	QComboBox *m_missing_combo;                // dictionary input: missing words typed, suggested or pronounced
	QComboBox *m_language_combo;               // espeak-ng language (data: code)
	QLabel *m_language_hint;
	QComboBox *m_word_labels_combo;            // phonemic input: orthographic layer for word labels
	DictionaryField *m_dict_field;
	QLineEdit *m_user_dict_edit;
	QLineEdit *m_phone_map_edit;
	QString m_auto_phone_map;                  // the phone map filled in for the current dictionary, if any
	QLineEdit *m_word_layer_edit;
	QCheckBox *m_tags_check;                   // copy the items of tag layers onto the aligned words
	QLineEdit *m_tags_edit;                    // their names, separated by spaces
	QLabel *m_tags_status = nullptr;           // single mode: the named layers that the annotation lacks
	QLineEdit *m_phone_layer_edit;
	QCheckBox *m_pauses_check;
	QCheckBox *m_refine_check;
	QCheckBox *m_review_check;
	QDoubleSpinBox *m_threshold_spin;
	QLineEdit *m_review_layer_edit;
};

} // namespace phonometrica

#endif // PHONOMETRICA_ALIGN_DIALOG_HPP
