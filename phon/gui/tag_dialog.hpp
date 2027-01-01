// Phonometrica — settings for "Tag parts of speech": tag the words of an orthographic transcription with their part of
// speech, lemma and morphological features (Tagger), in new layers.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// With an annotation, the user picks one of its interval layers; without one (batch mode, from the Speech menu), the
// user picks annotations of the project and the name of the layer to tag in each. The model is that of a plugin or a
// file (see TaggingModelField). Settings are remembered between sessions (tag/...).

#ifndef PHONOMETRICA_TAG_DIALOG_HPP
#define PHONOMETRICA_TAG_DIALOG_HPP

#include <QDialog>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <phon/application/annotation.hpp>
#include <phon/application/tagger.hpp>

namespace phonometrica {

class TaggingModelField;

class TagDialog final : public QDialog
{
	Q_OBJECT

public:

	// With `annot`, tag one of its layers (`layer` is the 0-based index to preselect, or -1). Without it, choose
	// annotations from the project.
	TagDialog(QWidget *parent, Handle<Annotation> annot = {}, intptr_t layer = -1);

	Tagger::Options options() const;

	// Single mode: 0-based index of the source layer.
	intptr_t sourceLayer() const;

	// Batch mode: the chosen annotations and the name of the layer to tag in each.
	Array<Handle<Annotation>> selectedAnnotations() const;

	// Batch mode: tick only the given annotations in the list.
	void preselectAnnotations(const Array<Handle<Annotation>> &annots);
	String sourceLayerName() const;
	bool saveAnnotations() const;

	void accept() override;

private:

	void updateOutputs();
	void saveSettings() const;

	Handle<Annotation> m_annot;
	Array<Handle<Annotation>> m_candidates;
	std::vector<intptr_t> m_layer_indices;

	QComboBox *m_layer_combo = nullptr;        // single mode
	QListWidget *m_annot_list = nullptr;       // batch mode
	QComboBox *m_layer_name_combo = nullptr;   // batch mode
	QCheckBox *m_save_check = nullptr;         // batch mode

	TaggingModelField *m_model_field;
	QCheckBox *m_pos_check;
	QCheckBox *m_lemma_check;
	QCheckBox *m_features_check;
	QLineEdit *m_pos_edit;
	QLineEdit *m_lemma_edit;
	QLineEdit *m_features_edit;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TAG_DIALOG_HPP
