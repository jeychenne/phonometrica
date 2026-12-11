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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/align_dialog.hpp>
#include <phon/gui/dialog_scroll.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/phonetize_dialog.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString qstr(const String &s) { return QString::fromUtf8(s.data(), int(s.size())); }
static String pstr(const QString &s) { return String(s.toUtf8().constData()); }

PhonetizeDialog::PhonetizeDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer) :
	QDialog(parent), m_annot(std::move(annot))
{
	setWindowTitle(m_annot ? tr("Phonetize transcription") : tr("Phonetize transcriptions"));

	// The content scrolls when the screen is too small for it; the buttons stay visible below it.
	auto *dialog_layout = new QVBoxLayout(this);
	auto *layout = addScrollingContent(this, dialog_layout);
	QSettings settings;

	auto *intro = new QLabel(tr("Converts an orthographic transcription into a phonemic one, in IPA, in a new layer with "
	                            "the same intervals and one IPA word per word. Check and correct it, then align it with "
	                            "<b>Align transcription</b> as a phonemic transcription, with the orthographic layer as "
	                            "<i>Word labels</i> to keep its words."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	// --- What to convert ---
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
		source_form->addRow(tr("Layer to convert:"), m_layer_combo);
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
		m_layer_name_combo->setCurrentText(settings.value("phonetize/source_layer",
		                                   settings.value("align/source_layer", tr("transcription"))).toString());
		m_layer_name_combo->setToolTip(tr("Name of the interval layer that holds the transcription in each annotation"));
		source_form->addRow(tr("Layer to convert:"), m_layer_name_combo);

		m_save_check = new QCheckBox(tr("Save the annotations that are not open"), this);
		m_save_check->setChecked(settings.value("phonetize/save", false).toBool());
		m_save_check->setToolTip(tr("Annotations open in a view are updated there and can be checked before saving"));
		source_form->addRow(QString(), m_save_check);
	}
	layout->addWidget(source_box);

	// --- How ---
	const bool espeak = ForcedAligner::espeak_available();
	auto *pron_box = new QGroupBox(tr("Pronunciation"), this);
	auto *pron_form = new QFormLayout(pron_box);
	m_dict_radio = new QRadioButton(tr("Pronunciation dictionary"), this);
	m_espeak_radio = new QRadioButton(tr("espeak-ng (no dictionary)"), this);
	auto *radio_box = new QVBoxLayout;
	radio_box->addWidget(m_dict_radio);
	radio_box->addWidget(m_espeak_radio);
	m_espeak_radio->setVisible(espeak);
	pron_form->addRow(tr("Use:"), radio_box);
	((settings.value("phonetize/input", "dictionary").toString() == "espeak" && espeak) ? m_espeak_radio : m_dict_radio)->setChecked(true);
	connect(m_dict_radio, &QRadioButton::toggled, this, &PhonetizeDialog::updateInput);

	auto *dict_row = new QHBoxLayout;
	m_dict_edit = new QLineEdit(settings.value("align/dictionary").toString(), this);
	m_dict_edit->setPlaceholderText(tr("Pronunciation dictionary in MFA format (e.g. french_mfa.dict)"));
	m_dict_button = new QPushButton(tr("Browse..."), this);
	dict_row->addWidget(m_dict_edit);
	dict_row->addWidget(m_dict_button);
	auto *dict_field = new QVBoxLayout;
	dict_field->addLayout(dict_row);
	m_espeak_missing_check = new QCheckBox(tr("Pronounce words missing from the dictionary with espeak-ng"), this);
	m_espeak_missing_check->setChecked(settings.value("phonetize/espeak_missing", false).toBool());
	m_espeak_missing_check->setVisible(espeak);
	dict_field->addWidget(m_espeak_missing_check);
	connect(m_espeak_missing_check, &QCheckBox::toggled, this, &PhonetizeDialog::updateInput);
	pron_form->addRow(tr("Dictionary:"), dict_field);
	connect(m_dict_button, &QPushButton::clicked, this, [this]() {
		auto start = QFileInfo(m_dict_edit->text()).absolutePath();
		auto path = QFileDialog::getOpenFileName(this, tr("Select pronunciation dictionary"), start,
		                                         tr("Dictionary (*.dict *.txt);;All files (*)"));
		if (!path.isEmpty()) m_dict_edit->setText(path);
	});

	m_language_combo = new QComboBox(this);
	if (espeak)
	{
		AlignDialog::fillLanguageCombo(m_language_combo);
		pron_form->addRow(tr("Language:"), m_language_combo);
	}
	else
	{
		m_language_combo->hide();
	}

	m_user_dict_edit = new QLineEdit(settings.value("align/user_dictionary", AlignDialog::defaultUserDictionary()).toString(), this);
	m_user_dict_edit->setToolTip(tr("Your own pronunciations (MFA format), used first; shared with forced alignment"));
	pron_form->addRow(tr("Your entries:"), m_user_dict_edit);
	layout->addWidget(pron_box);

	// --- Result ---
	auto *out_box = new QGroupBox(tr("Result"), this);
	auto *out_form = new QFormLayout(out_box);
	m_output_edit = new QLineEdit(settings.value("phonetize/layer", QStringLiteral("ipa")).toString(), this);
	out_form->addRow(tr("New layer:"), m_output_edit);
	auto *out_hint = new QLabel(tr("<small>Words are separated by spaces; phones of several letters are written with a "
	                               "tie bar (<i>d͡ʒ</i>). Words that cannot be converted are copied between asterisks "
	                               "(<i>*word*</i>): correct them before aligning.</small>"), this);
	out_hint->setWordWrap(true);
	out_hint->setTextFormat(Qt::RichText);
	Theme::setTone(out_hint, TextTone::Hint);
	out_form->addRow(QString(), out_hint);
	layout->addWidget(out_box);
	layout->addStretch();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Phonetize"));
	auto *help = new QToolButton(this);
	help->setIcon(Theme::icon(":/icons/circle-help.svg"));
	help->setToolTip(tr("Help on phonetization"));
	help->setAutoRaise(true);
	connect(help, &QToolButton::clicked, this, [this]() { HelpBrowser::showPage(QStringLiteral("speech#phonetize-transcription"), this); });
	buttons->addButton(help, QDialogButtonBox::HelpRole);
	connect(buttons, &QDialogButtonBox::accepted, this, &PhonetizeDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	dialog_layout->addWidget(buttons);

	updateInput();
	fitDialogToContent(this, 520);
}

void PhonetizeDialog::updateInput()
{
	const bool dict = m_dict_radio->isChecked();
	m_dict_edit->setEnabled(dict);
	m_dict_button->setEnabled(dict);
	m_espeak_missing_check->setEnabled(dict);
	m_language_combo->setEnabled(usesLanguage());
}

bool PhonetizeDialog::usesLanguage() const
{
	return m_espeak_radio->isChecked() || (m_dict_radio->isChecked() && m_espeak_missing_check->isChecked());
}

void PhonetizeDialog::accept()
{
	if (m_dict_radio->isChecked() && !QFileInfo::exists(m_dict_edit->text().trimmed()))
	{
		QMessageBox::warning(this, windowTitle(), tr("Please select a pronunciation dictionary."));
		return;
	}
	if (usesLanguage() && ForcedAligner::espeak_available() && m_language_combo->currentIndex() < 0)
	{
		QMessageBox::warning(this, windowTitle(), tr("Please choose the language of the transcription."));
		return;
	}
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
	if (m_output_edit->text().trimmed().isEmpty())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please give a name to the new layer."));
		return;
	}
	saveSettings();
	QDialog::accept();
}

void PhonetizeDialog::saveSettings() const
{
	QSettings s;
	s.setValue("phonetize/input", m_espeak_radio->isChecked() ? "espeak" : "dictionary");
	s.setValue("phonetize/layer", m_output_edit->text().trimmed());
	s.setValue("align/dictionary", m_dict_edit->text().trimmed());
	s.setValue("align/user_dictionary", m_user_dict_edit->text().trimmed());
	if (ForcedAligner::espeak_available())
	{
		s.setValue("align/language", m_language_combo->currentData().toString());
		s.setValue("phonetize/espeak_missing", m_espeak_missing_check->isChecked());
	}
	if (m_layer_name_combo) s.setValue("phonetize/source_layer", m_layer_name_combo->currentText().trimmed());
	if (m_save_check) s.setValue("phonetize/save", m_save_check->isChecked());
}

Phonetizer::Options PhonetizeDialog::options() const
{
	Phonetizer::Options o;
	o.input = m_espeak_radio->isChecked() ? Phonetizer::Input::Espeak : Phonetizer::Input::Dictionary;
	o.dictionary_path = pstr(m_dict_edit->text().trimmed());
	o.user_dictionary_path = pstr(m_user_dict_edit->text().trimmed());
	if (usesLanguage() && ForcedAligner::espeak_available())
		o.language = pstr(m_language_combo->currentData().toString());
	o.layer = pstr(m_output_edit->text().trimmed());
	return o;
}

intptr_t PhonetizeDialog::sourceLayer() const
{
	if (!m_layer_combo || m_layer_combo->currentIndex() < 0) return -1;
	return m_layer_indices[size_t(m_layer_combo->currentIndex())];
}

void PhonetizeDialog::preselectAnnotations(const Array<Handle<Annotation>> &annots)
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

Array<Handle<Annotation>> PhonetizeDialog::selectedAnnotations() const
{
	Array<Handle<Annotation>> result;
	if (!m_annot_list) return result;
	for (int i = 0; i < m_annot_list->count(); i++)
		if (m_annot_list->item(i)->checkState() == Qt::Checked)
			result.append(m_candidates[i]);
	return result;
}

String PhonetizeDialog::sourceLayerName() const
{
	return m_layer_name_combo ? pstr(m_layer_name_combo->currentText().trimmed()) : String();
}

bool PhonetizeDialog::saveAnnotations() const
{
	return m_save_check && m_save_check->isChecked();
}

QString phonetizeSummary(int converted, const std::vector<String> &unknown)
{
	QString msg = QObject::tr("%n interval(s) converted.", nullptr, converted);
	if (!unknown.empty())
	{
		QStringList words;
		for (size_t i = 0; i < unknown.size() && i < 30; i++) words << qstr(unknown[i]);
		if (unknown.size() > 30) words << QStringLiteral("...");
		msg += QObject::tr("\n\n%n word(s) could not be converted and were copied between asterisks: correct them "
		                   "before aligning, or add them to your entries.\n\n%1", nullptr, int(unknown.size()))
		           .arg(words.join(QStringLiteral(", ")));
	}
	return msg;
}

} // namespace phonometrica
