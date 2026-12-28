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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <phon/application/project.hpp>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/dialog_scroll.hpp>
#include <phon/gui/tag_dialog.hpp>
#include <phon/gui/tagging_model_field.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString qstr(const String &s) { return QString::fromUtf8(s.data(), int(s.size())); }
static String pstr(const QString &s) { return String(s.toUtf8().constData()); }

TagDialog::TagDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer) :
	QDialog(parent), m_annot(std::move(annot))
{
	setWindowTitle(m_annot ? tr("Tag parts of speech") : tr("Tag transcriptions"));

	// The content scrolls when the screen is too small for it; the buttons stay visible below it.
	auto *dialog_layout = new QVBoxLayout(this);
	auto *layout = addScrollingContent(this, dialog_layout);
	DialogSettings settings;

	auto *intro = new QLabel(tr("Tags each word of an orthographic transcription with its part of speech, lemma and "
	                            "morphological features, in new layers with the same events. Each layer has one item "
	                            "per word, so it can label the words of an aligned layer. Punctuation is ignored."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	// --- What to tag ---
	auto *source_box = new QGroupBox(tr("Transcription"), this);
	auto *source_form = new QFormLayout(source_box);
	if (m_annot)
	{
		m_layer_combo = new QComboBox(this);
		for (intptr_t i = 0; i < m_annot->layer_count(); i++)
		{
			if (m_annot->layer_has_instants(i)) continue;
			m_layer_indices.push_back(i);
			m_layer_combo->addItem(QString("%1. %2").arg(i + 1).arg(qstr(m_annot->get_layer_label(i))));
			if (i == layer) m_layer_combo->setCurrentIndex(m_layer_combo->count() - 1);
		}
		source_form->addRow(tr("Layer to tag:"), m_layer_combo);
	}
	else
	{
		m_annot_list = new QListWidget(this);
		m_annot_list->setObjectName(QStringLiteral("checkList")); // bordered by the theme
		m_annot_list->setMinimumHeight(120);
		QStringList names;
		for (auto &a : Project::get()->get_annotations())
		{
			m_candidates.append(a);
			auto *item = new QListWidgetItem(qstr(a->browser_label()), m_annot_list);
			item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
			item->setCheckState(Qt::Checked);
			if (a->loaded())
				for (intptr_t i = 0; i < a->layer_count(); i++)
					if (!a->layer_has_instants(i) && !names.contains(qstr(a->get_layer_label(i))))
						names << qstr(a->get_layer_label(i));
		}
		auto *annot_field = new QVBoxLayout;
		annot_field->addWidget(m_annot_list);
		auto *select_row = new QHBoxLayout;
		auto *select_all = new QPushButton(tr("Select all"), this);
		auto *select_none = new QPushButton(tr("Select none"), this);
		auto *count_label = new QLabel(this);
		Theme::setTone(count_label, TextTone::Hint);
		select_row->addWidget(select_all);
		select_row->addWidget(select_none);
		select_row->addStretch();
		select_row->addWidget(count_label);
		annot_field->addLayout(select_row);
		source_form->addRow(tr("Annotations:"), annot_field);

		auto set_all = [this](Qt::CheckState state) {
			for (int i = 0; i < m_annot_list->count(); i++)
				m_annot_list->item(i)->setCheckState(state);
		};
		connect(select_all, &QPushButton::clicked, this, [set_all]() { set_all(Qt::Checked); });
		connect(select_none, &QPushButton::clicked, this, [set_all]() { set_all(Qt::Unchecked); });
		auto update_count = [this, count_label]() {
			count_label->setText(tr("%1 of %2 selected").arg(selectedAnnotations().size()).arg(m_annot_list->count()));
		};
		connect(m_annot_list, &QListWidget::itemChanged, this, update_count);
		update_count();

		m_layer_name_combo = new QComboBox(this);
		m_layer_name_combo->setEditable(true);
		m_layer_name_combo->addItems(names);
		m_layer_name_combo->setCurrentText(settings.value("tag/source_layer",
		                                   settings.value("align/source_layer", tr("transcription"))).toString());
		m_layer_name_combo->setToolTip(tr("Name of the interval layer that holds the transcription in each annotation"));
		source_form->addRow(tr("Layer to tag:"), m_layer_name_combo);

		m_save_check = new QCheckBox(tr("Save the annotations that are not open"), this);
		m_save_check->setChecked(settings.value("tag/save", false).toBool());
		m_save_check->setToolTip(tr("Annotations open in a view are updated there and can be checked before saving"));
		source_form->addRow(QString(), m_save_check);
	}
	layout->addWidget(source_box);

	// --- Model ---
	auto *model_box = new QGroupBox(tr("Model"), this);
	auto *model_form = new QFormLayout(model_box);
	m_model_field = new TaggingModelField(this);
	model_form->addRow(tr("Model:"), m_model_field);
	layout->addWidget(model_box);

	// --- Result ---
	auto *out_box = new QGroupBox(tr("Result"), this);
	auto *out_grid = new QGridLayout(out_box);
	auto add_output = [&](int row, const QString &label, const char *key, bool on, const char *setting, const QString &name,
	                      QCheckBox **check, QLineEdit **edit) {
		*check = new QCheckBox(label, this);
		(*check)->setChecked(settings.value(key, on).toBool());
		*edit = new QLineEdit(settings.value(setting, name).toString(), this);
		(*edit)->setToolTip(tr("Name of the new layer"));
		out_grid->addWidget(*check, row, 0);
		out_grid->addWidget(*edit, row, 1);
		connect(*check, &QCheckBox::toggled, this, &TagDialog::updateOutputs);
	};
	add_output(0, tr("Part of speech"), "tag/pos", true, "tag/pos_layer", QStringLiteral("pos"), &m_pos_check, &m_pos_edit);
	add_output(1, tr("Lemma"), "tag/lemma", true, "tag/lemma_layer", QStringLiteral("lemma"), &m_lemma_check, &m_lemma_edit);
	add_output(2, tr("Morphological features"), "tag/features", false, "tag/features_layer", QStringLiteral("morph"),
	           &m_features_check, &m_features_edit);
	out_grid->setColumnStretch(1, 1);
	auto *out_hint = new QLabel(tr("<small>Parts of speech are those of Universal Dependencies (NOUN, VERB, DET...). "
	                               "The labels of the parts of a word are joined with <i>+</i>: <i>l'homme</i> is "
	                               "<i>DET+NOUN</i>, <i>don't</i> is <i>AUX+PART</i>.</small>"), this);
	out_hint->setWordWrap(true);
	out_hint->setTextFormat(Qt::RichText);
	Theme::setTone(out_hint, TextTone::Hint);
	out_grid->addWidget(out_hint, 3, 0, 1, 2);
	layout->addWidget(out_box);
	layout->addStretch();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Tag"));
	connect(buttons, &QDialogButtonBox::accepted, this, &TagDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	dialog_layout->addWidget(buttons);

	updateOutputs();
	fitDialogToContent(this, 520);
}

void TagDialog::updateOutputs()
{
	m_pos_edit->setEnabled(m_pos_check->isChecked());
	m_lemma_edit->setEnabled(m_lemma_check->isChecked());
	m_features_edit->setEnabled(m_features_check->isChecked());
}

void TagDialog::accept()
{
	if (m_layer_combo && m_layer_combo->count() == 0)
	{
		QMessageBox::warning(this, windowTitle(), tr("This annotation has no interval layer."));
		return;
	}
	if (m_annot_list && selectedAnnotations().empty())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please select at least one annotation."));
		return;
	}
	if (!m_pos_check->isChecked() && !m_lemma_check->isChecked() && !m_features_check->isChecked())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please choose at least one layer to create."));
		return;
	}
	for (auto [check, edit] : { std::pair(m_pos_check, m_pos_edit), std::pair(m_lemma_check, m_lemma_edit),
	                            std::pair(m_features_check, m_features_edit) })
	{
		if (check->isChecked() && edit->text().trimmed().isEmpty())
		{
			QMessageBox::warning(this, windowTitle(), tr("Please give a name to each new layer."));
			return;
		}
	}
	// Last, since it may download the file.
	if (!m_model_field->ensureFile())
		return;
	saveSettings();
	QDialog::accept();
}

void TagDialog::saveSettings() const
{
	DialogSettings s;
	m_model_field->saveSettings();
	s.setValue("tag/pos", m_pos_check->isChecked());
	s.setValue("tag/lemma", m_lemma_check->isChecked());
	s.setValue("tag/features", m_features_check->isChecked());
	s.setValue("tag/pos_layer", m_pos_edit->text().trimmed());
	s.setValue("tag/lemma_layer", m_lemma_edit->text().trimmed());
	s.setValue("tag/features_layer", m_features_edit->text().trimmed());
	if (m_layer_name_combo) s.setValue("tag/source_layer", m_layer_name_combo->currentText().trimmed());
	if (m_save_check) s.setValue("tag/save", m_save_check->isChecked());
}

Tagger::Options TagDialog::options() const
{
	Tagger::Options o;
	o.model_path = pstr(m_model_field->path());
	o.pos = m_pos_check->isChecked();
	o.lemma = m_lemma_check->isChecked();
	o.features = m_features_check->isChecked();
	o.pos_layer = pstr(m_pos_edit->text().trimmed());
	o.lemma_layer = pstr(m_lemma_edit->text().trimmed());
	o.features_layer = pstr(m_features_edit->text().trimmed());
	return o;
}

intptr_t TagDialog::sourceLayer() const
{
	if (!m_layer_combo || m_layer_combo->currentIndex() < 0) return -1;
	return m_layer_indices[size_t(m_layer_combo->currentIndex())];
}

void TagDialog::preselectAnnotations(const Array<Handle<Annotation>> &annots)
{
	if (!m_annot_list) return;
	for (int i = 0; i < m_annot_list->count(); i++)
	{
		bool on = false;
		for (auto &a : annots)
			if (a.get() == m_candidates[i].get()) on = true;
		m_annot_list->item(i)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
	}
}

Array<Handle<Annotation>> TagDialog::selectedAnnotations() const
{
	Array<Handle<Annotation>> result;
	if (!m_annot_list) return result;
	for (int i = 0; i < m_annot_list->count(); i++)
		if (m_annot_list->item(i)->checkState() == Qt::Checked)
			result.append(m_candidates[i]);
	return result;
}

String TagDialog::sourceLayerName() const
{
	return m_layer_name_combo ? pstr(m_layer_name_combo->currentText().trimmed()) : String();
}

bool TagDialog::saveAnnotations() const
{
	return m_save_check && m_save_check->isChecked();
}

} // namespace phonometrica
