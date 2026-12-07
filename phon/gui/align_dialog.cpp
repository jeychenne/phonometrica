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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/align_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/model_download.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Where "Download..." fetches the acoustic model from: facebook/wav2vec2-xlsr-53-espeak-cv-ft converted with
// tools/convert_wav2vec2.py --type f16 --license apache-2.0, as an asset of a release of github.com/jeychenne/models.
// If the file is replaced, update ALIGN_MODEL_SIZE and ALIGN_MODEL_SHA256 too (sha256sum), and preferably publish it
// under a new tag so that older versions of Phonometrica still find the file they expect. Empty: no download location,
// the button is disabled. The environment variable PHON_ALIGN_MODEL_URL overrides it (a mirror, or a local copy for
// testing); the file must be the same.
static const char *ALIGN_MODEL_URL =
	"https://github.com/jeychenne/models/releases/download/alignment-v1/wav2vec2-xlsr-53-espeak-cv-ft-f16.gguf";
static constexpr qint64 ALIGN_MODEL_SIZE = 657556736;
static const char *ALIGN_MODEL_SHA256 = "b2e88b3fe4106108f2dd9d3fdeb147087e68115c7d71f0d553b77f3ddcdcd249";

static QString qstr(const String &s) { return QString::fromUtf8(s.data(), int(s.size())); }
static String pstr(const QString &s) { return String(s.toUtf8().constData()); }

static QString alignModelUrl()
{
	auto url = qEnvironmentVariable("PHON_ALIGN_MODEL_URL");
	return url.isEmpty() ? QString::fromUtf8(ALIGN_MODEL_URL) : url;
}

static DownloadableModel alignmentModel()
{
	DownloadableModel m;
	m.name = QStringLiteral("wav2vec2-xlsr-53-espeak-cv-ft (GGUF, f16)");
	m.file_name = QStringLiteral("wav2vec2-xlsr-53-espeak-cv-ft-f16.gguf");
	m.url = QUrl(alignModelUrl());
	m.size = ALIGN_MODEL_SIZE;
	m.sha256 = ALIGN_MODEL_SHA256;
	m.source_url = QStringLiteral("https://huggingface.co/facebook/wav2vec2-xlsr-53-espeak-cv-ft");
	m.notice = QStringLiteral(
		"Multilingual phone recognizer by Meta AI (Facebook AI Research): wav2vec2 XLSR-53 fine-tuned on\n"
		"Common Voice with phone transcriptions from espeak, released under the Apache License, Version 2.0.\n\n"
		"This file is a modified version of the original model: its PyTorch weights were converted to the GGUF\n"
		"format, stored as 16-bit floating-point numbers, by tools/convert_wav2vec2.py from Phonometrica's\n"
		"source code (https://github.com/jeychenne/phonometrica). Phonometrica uses it for forced alignment.");
	m.licence_resource = QStringLiteral(":/licenses/Apache-2.0.txt");
	return m;
}

AlignDialog::AlignDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer) :
	QDialog(parent), m_annot(std::move(annot))
{
	setWindowTitle(tr("Align transcription"));
	setMinimumWidth(560);

	auto *layout = new QVBoxLayout(this);
	QSettings settings;

	// --- What to align ---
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
		source_form->addRow(tr("Layer to align:"), m_layer_combo);
	}
	else
	{
		m_annot_list = new QListWidget(this);
		m_annot_list->setObjectName(QStringLiteral("checkList")); // bordered by the theme
		m_annot_list->setMinimumHeight(120);
		QStringList names;
		for (auto &a : Project::get()->get_annotations())
		{
			if (!a->has_sound()) continue;
			m_candidates.append(a);
			auto *item = new QListWidgetItem(qstr(a->browser_label()), m_annot_list);
			item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
			item->setCheckState(Qt::Checked);
			// Layer names are only known for annotations that are already loaded.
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
		m_layer_name_combo->setCurrentText(settings.value("align/source_layer", tr("transcription")).toString());
		m_layer_name_combo->setToolTip(tr("Name of the interval layer that holds the transcription in each annotation"));
		source_form->addRow(tr("Layer to align:"), m_layer_name_combo);

		m_save_check = new QCheckBox(tr("Save the annotations that are not open"), this);
		m_save_check->setChecked(settings.value("align/save", false).toBool());
		m_save_check->setToolTip(tr("Annotations open in a view are updated there and can be checked before saving"));
		source_form->addRow(QString(), m_save_check);
	}

	m_ortho_radio = new QRadioButton(tr("Orthographic, with a pronunciation dictionary"), this);
	m_phones_radio = new QRadioButton(tr("Phonemic (phones in IPA, words separated by spaces)"), this);
	auto *radio_box = new QVBoxLayout;
	radio_box->addWidget(m_ortho_radio);
	radio_box->addWidget(m_phones_radio);
	source_form->addRow(tr("Transcription is:"), radio_box);
	(settings.value("align/input", "dictionary").toString() == "phones" ? m_phones_radio : m_ortho_radio)->setChecked(true);
	connect(m_ortho_radio, &QRadioButton::toggled, this, &AlignDialog::onInputChanged);

	auto *dict_row = new QHBoxLayout;
	m_dict_edit = new QLineEdit(settings.value("align/dictionary").toString(), this);
	m_dict_edit->setPlaceholderText(tr("Pronunciation dictionary in MFA format (e.g. french_mfa.dict)"));
	m_dict_button = new QPushButton(tr("Browse..."), this);
	dict_row->addWidget(m_dict_edit);
	dict_row->addWidget(m_dict_button);
	auto *dict_field = new QVBoxLayout;
	dict_field->addLayout(dict_row);
	connect(m_dict_button, &QPushButton::clicked, this, &AlignDialog::onBrowseDictionary);

	auto *dict_hint = new QLabel(
		tr("<small>Dictionaries for many languages: "
		   "<a href=\"https://mfa-models.readthedocs.io/en/latest/dictionary/index.html\">MFA dictionaries</a> "
		   "(CC BY 4.0). Phone symbols must be IPA.</small>"), this);
	dict_hint->setTextFormat(Qt::RichText);
	dict_hint->setOpenExternalLinks(true);
	dict_hint->setWordWrap(true);
	// In the same field as the dictionary: QFormLayout measures word-wrapped text in a row without a label at the wrong
	// width, which leaves blank space around it.
	dict_field->addWidget(dict_hint);
	source_form->addRow(tr("Dictionary:"), dict_field);

	m_user_dict_edit = new QLineEdit(settings.value("align/user_dictionary", defaultUserDictionary()).toString(), this);
	m_user_dict_edit->setToolTip(tr("Pronunciations you enter for unknown words are saved here and used first"));
	source_form->addRow(tr("Your entries:"), m_user_dict_edit);
	layout->addWidget(source_box);

	// --- Model ---
	auto *model_box = new QGroupBox(tr("Acoustic model"), this);
	auto *model_form = new QFormLayout(model_box);
	auto *model_row = new QHBoxLayout;
	auto model_path = settings.value("align/model_path").toString();
	if (model_path.isEmpty() || !QFileInfo::exists(model_path))
	{
		// Nothing chosen yet, or the file was removed: use the downloaded model if there is one.
		auto installed = ModelDownloadDialog::installedPath(alignmentModel());
		if (!installed.isEmpty()) model_path = QDir::toNativeSeparators(installed);
	}
	m_model_edit = new QLineEdit(model_path, this);
	m_model_edit->setPlaceholderText(tr("wav2vec2 phone recogniser in GGUF format"));
	auto *model_button = new QPushButton(tr("Browse..."), this);
	QPushButton *download_button = nullptr;
	if (ForcedAligner::available())
	{
		download_button = new QPushButton(tr("Download..."), this);
		if (alignModelUrl().isEmpty())
		{
			download_button->setEnabled(false);
			download_button->setToolTip(tr("No download location is set in this version of Phonometrica"));
		}
		connect(download_button, &QPushButton::clicked, this, &AlignDialog::onDownloadModel);
	}
	auto *help = new QToolButton(this);
	help->setIcon(Theme::icon(":/icons/circle-help.svg"));
	help->setToolTip(tr("Help on forced alignment"));
	help->setAutoRaise(true);
	connect(help, &QToolButton::clicked, this, [this]() { HelpBrowser::showPage(QStringLiteral("speech#align-transcription"), this); });
	model_row->addWidget(m_model_edit);
	model_row->addWidget(model_button);
	if (download_button) model_row->addWidget(download_button);
	model_row->addWidget(help);
	auto *model_field = new QVBoxLayout;
	model_field->addLayout(model_row);
	connect(model_button, &QPushButton::clicked, this, &AlignDialog::onBrowseModel);
	if (download_button)
	{
		auto *model_hint = new QLabel(
			tr("<small>Download... fetches Meta's multilingual phone recognizer "
			   "<a href=\"https://huggingface.co/facebook/wav2vec2-xlsr-53-espeak-cv-ft\">wav2vec2-xlsr-53-espeak-cv-ft</a>, "
			   "converted for Phonometrica (%1, Apache 2.0 license, saved next to the model). "
			   "It is stored in your user data folder and only needs to be downloaded once.</small>")
				.arg(ModelDownloadDialog::formatSize(ALIGN_MODEL_SIZE)), this);
		model_hint->setTextFormat(Qt::RichText);
		model_hint->setOpenExternalLinks(true);
		model_hint->setWordWrap(true);
		// In the same field as the model: QFormLayout measures word-wrapped text in a row without a label at the wrong
		// width, which leaves blank space around it.
		model_field->addWidget(model_hint);
	}
	// Shown when the path does not lead to a file (e.g. the model was deleted).
	auto *model_status = new QLabel(this);
	model_status->setWordWrap(true);
	Theme::setTone(model_status, TextTone::Error);
	model_field->insertWidget(1, model_status); // right under the field, above the hint
	auto update_status = [this, model_status, download_button]() {
		auto path = m_model_edit->text().trimmed();
		bool missing = !path.isEmpty() && !QFileInfo(path).isFile();
		model_status->setVisible(missing);
		if (missing)
			model_status->setText(download_button && download_button->isEnabled()
				? tr("This file does not exist. Click Download... to get the model again, or select another file.")
				: tr("This file does not exist. Please select another file."));
	};
	connect(m_model_edit, &QLineEdit::textChanged, this, update_status);
	update_status();
	model_form->addRow(tr("Model:"), model_field);
	layout->addWidget(model_box);

	// --- Output ---
	auto *out_box = new QGroupBox(tr("Result"), this);
	auto *out_form = new QFormLayout(out_box);
	m_word_layer_edit = new QLineEdit(settings.value("align/word_layer", tr("words")).toString(), this);
	m_phone_layer_edit = new QLineEdit(settings.value("align/phone_layer", tr("phones")).toString(), this);
	out_form->addRow(tr("Word layer:"), m_word_layer_edit);
	out_form->addRow(tr("Phone layer:"), m_phone_layer_edit);

	m_pauses_check = new QCheckBox(tr("Detect pauses between words"), this);
	m_pauses_check->setChecked(settings.value("align/pauses", true).toBool());
	out_form->addRow(QString(), m_pauses_check);
	m_refine_check = new QCheckBox(tr("Refine boundaries at spectral changes"), this);
	m_refine_check->setChecked(settings.value("align/refine", true).toBool());
	out_form->addRow(QString(), m_refine_check);

	auto *review_row = new QHBoxLayout;
	m_review_check = new QCheckBox(tr("Mark phones to check, below confidence"), this);
	m_review_check->setChecked(settings.value("align/review", true).toBool());
	m_threshold_spin = new QDoubleSpinBox(this);
	m_threshold_spin->setRange(0.0, 1.0);
	m_threshold_spin->setSingleStep(0.001);
	m_threshold_spin->setDecimals(3);
	m_threshold_spin->setValue(settings.value("align/threshold", 0.001).toDouble());
	m_threshold_spin->setToolTip(tr("Confidence is the model's average probability for the phone (0 to 1)"));
	review_row->addWidget(m_review_check);
	review_row->addWidget(m_threshold_spin);
	review_row->addStretch();
	out_form->addRow(QString(), review_row);
	m_review_layer_edit = new QLineEdit(settings.value("align/review_layer", tr("check")).toString(), this);
	m_review_layer_edit->setToolTip(tr("Instant layer with one instant on each phone to check"));
	out_form->addRow(tr("Layer of phones to check:"), m_review_layer_edit);
	connect(m_review_check, &QCheckBox::toggled, m_threshold_spin, &QWidget::setEnabled);
	connect(m_review_check, &QCheckBox::toggled, m_review_layer_edit, &QWidget::setEnabled);
	m_threshold_spin->setEnabled(m_review_check->isChecked());
	m_review_layer_edit->setEnabled(m_review_check->isChecked());
	layout->addWidget(out_box);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Align"));
	connect(buttons, &QDialogButtonBox::accepted, this, &AlignDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	onInputChanged();

	// Open at the preferred size. Word-wrapped text makes Qt open the dialog at its minimum height, which squeezes the
	// rows of the Transcription box on top of each other.
	resize(sizeHint().expandedTo(minimumSize()));
}

QString AlignDialog::defaultUserDictionary()
{
	auto dir = qstr(Settings::settings_directory());
	return QDir(dir).filePath(QStringLiteral("pronunciations.dict"));
}

void AlignDialog::onInputChanged()
{
	bool dict = m_ortho_radio->isChecked();
	m_dict_edit->setEnabled(dict);
	m_dict_button->setEnabled(dict);
	m_user_dict_edit->setEnabled(dict);
}

void AlignDialog::onBrowseModel()
{
	auto start = QFileInfo(m_model_edit->text()).absolutePath();
	auto path = QFileDialog::getOpenFileName(this, tr("Select acoustic model"), start,
	                                         tr("GGUF model (*.gguf);;All files (*)"));
	if (!path.isEmpty()) m_model_edit->setText(path);
}

void AlignDialog::onDownloadModel()
{
	auto path = ModelDownloadDialog::download(this, alignmentModel());
	if (path.isEmpty()) return;
	m_model_edit->setText(QDir::toNativeSeparators(path));
	// Remember it even if this dialog is cancelled.
	QSettings().setValue("align/model_path", m_model_edit->text());
}

void AlignDialog::onBrowseDictionary()
{
	auto start = QFileInfo(m_dict_edit->text()).absolutePath();
	auto path = QFileDialog::getOpenFileName(this, tr("Select pronunciation dictionary"), start,
	                                         tr("Dictionary (*.dict *.txt);;All files (*)"));
	if (!path.isEmpty()) m_dict_edit->setText(path);
}

void AlignDialog::accept()
{
	auto model = m_model_edit->text().trimmed();
	if (model.isEmpty())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please select an acoustic model file, or click Download... to get one."));
		return;
	}
	if (!QFileInfo(model).isFile())
	{
		QMessageBox::warning(this, windowTitle(), tr("The acoustic model file does not exist:\n%1\n\n"
		                                             "Click Download... to get it again, or select another file.").arg(model));
		return;
	}
	if (m_ortho_radio->isChecked() && !QFileInfo::exists(m_dict_edit->text().trimmed()))
	{
		QMessageBox::warning(this, windowTitle(), tr("Please select a pronunciation dictionary."));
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
	if (m_word_layer_edit->text().trimmed().isEmpty() || m_phone_layer_edit->text().trimmed().isEmpty())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please give a name to the word and phone layers."));
		return;
	}
	saveSettings();
	QDialog::accept();
}

void AlignDialog::saveSettings() const
{
	QSettings s;
	s.setValue("align/model_path", m_model_edit->text().trimmed());
	s.setValue("align/input", m_phones_radio->isChecked() ? "phones" : "dictionary");
	s.setValue("align/dictionary", m_dict_edit->text().trimmed());
	s.setValue("align/user_dictionary", m_user_dict_edit->text().trimmed());
	s.setValue("align/word_layer", m_word_layer_edit->text().trimmed());
	s.setValue("align/phone_layer", m_phone_layer_edit->text().trimmed());
	s.setValue("align/review_layer", m_review_layer_edit->text().trimmed());
	s.setValue("align/pauses", m_pauses_check->isChecked());
	s.setValue("align/refine", m_refine_check->isChecked());
	s.setValue("align/review", m_review_check->isChecked());
	s.setValue("align/threshold", m_threshold_spin->value());
	if (m_layer_name_combo) s.setValue("align/source_layer", m_layer_name_combo->currentText().trimmed());
	if (m_save_check) s.setValue("align/save", m_save_check->isChecked());
}

ForcedAligner::Options AlignDialog::options() const
{
	ForcedAligner::Options o;
	o.model_path = pstr(m_model_edit->text().trimmed());
	o.input = m_phones_radio->isChecked() ? ForcedAligner::Input::Phones : ForcedAligner::Input::Dictionary;
	o.dictionary_path = pstr(m_dict_edit->text().trimmed());
	o.user_dictionary_path = pstr(m_user_dict_edit->text().trimmed());
	o.word_layer = pstr(m_word_layer_edit->text().trimmed());
	o.phone_layer = pstr(m_phone_layer_edit->text().trimmed());
	o.review_layer = pstr(m_review_layer_edit->text().trimmed());
	o.pauses = m_pauses_check->isChecked();
	o.params.refine = m_refine_check->isChecked();
	o.mark_low_confidence = m_review_check->isChecked();
	o.confidence_threshold = m_threshold_spin->value();
	return o;
}

intptr_t AlignDialog::sourceLayer() const
{
	if (!m_layer_combo || m_layer_combo->currentIndex() < 0) return -1;
	return m_layer_indices[size_t(m_layer_combo->currentIndex())];
}

Array<Handle<Annotation>> AlignDialog::selectedAnnotations() const
{
	Array<Handle<Annotation>> result;
	if (!m_annot_list) return result;
	for (int i = 0; i < m_annot_list->count(); i++)
		if (m_annot_list->item(i)->checkState() == Qt::Checked)
			result.append(m_candidates[i]);
	return result;
}

String AlignDialog::sourceLayerName() const
{
	return m_layer_name_combo ? pstr(m_layer_name_combo->currentText().trimmed()) : String();
}

bool AlignDialog::saveAnnotations() const
{
	return m_save_check && m_save_check->isChecked();
}

} // namespace phonometrica
