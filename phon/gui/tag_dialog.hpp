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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: settings for "Tag parts of speech": tag the words of an orthographic transcription with their part of     *
 * speech, lemma and morphological features (Tagger), in new layers. With an annotation, the user picks one of its     *
 * interval layers; without one (batch mode, from the Speech menu), the user picks annotations of the project and the  *
 * name of the layer to tag in each. The model is chosen as in "Align transcription": a file, or the one that          *
 * Download... fetches into the models folder. Settings are remembered between sessions (tag/...).                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
#include <phon/gui/model_download.hpp>

namespace phonometrica {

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

	// The French model that Download... fetches.
	static DownloadableModel frenchModel();

private:

	void onBrowseModel();
	void onDownloadModel();
	void updateOutputs();
	void saveSettings() const;

	Handle<Annotation> m_annot;
	Array<Handle<Annotation>> m_candidates;
	std::vector<intptr_t> m_layer_indices;

	QComboBox *m_layer_combo = nullptr;        // single mode
	QListWidget *m_annot_list = nullptr;       // batch mode
	QComboBox *m_layer_name_combo = nullptr;   // batch mode
	QCheckBox *m_save_check = nullptr;         // batch mode

	QLineEdit *m_model_edit;
	QCheckBox *m_pos_check;
	QCheckBox *m_lemma_check;
	QCheckBox *m_features_check;
	QLineEdit *m_pos_edit;
	QLineEdit *m_lemma_edit;
	QLineEdit *m_features_edit;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TAG_DIALOG_HPP
