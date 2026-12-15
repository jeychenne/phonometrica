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
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>
#include <phon/application/g2p.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/align_dialog.hpp>
#include <phon/gui/dialog_scroll.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/application/tagger.hpp>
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

// "a", "a and b", "a, b and c".
static QString joinNames(const QStringList &names)
{
	if (names.size() < 2) return names.join(QString());
	return QObject::tr("%1 and %2").arg(names.mid(0, names.size() - 1).join(", "), names.last());
}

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
	// The content scrolls when the screen is too small for it; the buttons stay visible below it.
	auto *dialog_layout = new QVBoxLayout(this);
	auto *layout = addScrollingContent(this, dialog_layout);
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

	const bool espeak = ForcedAligner::espeak_available();
	m_ortho_radio = new QRadioButton(tr("Orthographic, with a pronunciation dictionary"), this);
	m_espeak_radio = new QRadioButton(tr("Orthographic, pronounced by espeak-ng (no dictionary)"), this);
	m_phones_radio = new QRadioButton(tr("Phonemic (phones in IPA, words separated by spaces)"), this);
	auto *radio_box = new QVBoxLayout;
	radio_box->addWidget(m_ortho_radio);
	radio_box->addWidget(m_espeak_radio);
	radio_box->addWidget(m_phones_radio);
	source_form->addRow(tr("Transcription is:"), radio_box);
	m_espeak_radio->setVisible(espeak);
	{
		auto input = settings.value("align/input", "dictionary").toString();
		auto *radio = input == "phones" ? m_phones_radio : (input == "espeak" && espeak) ? m_espeak_radio : m_ortho_radio;
		radio->setChecked(true);
	}
	connect(m_ortho_radio, &QRadioButton::toggled, this, &AlignDialog::onInputChanged);
	connect(m_espeak_radio, &QRadioButton::toggled, this, &AlignDialog::onInputChanged);
	connect(m_phones_radio, &QRadioButton::toggled, this, &AlignDialog::onInputChanged);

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

	// With a dictionary, espeak-ng is optional for the words missing from it: it can suggest their pronunciation in
	// the unknown-words dialog, or pronounce them without asking.
	m_missing_combo = new QComboBox(this);
	m_missing_combo->addItem(tr("Type their pronunciation"), QStringLiteral("type"));
	m_missing_combo->addItem(tr("Suggest a pronunciation with espeak-ng, to check"), QStringLiteral("suggest"));
	m_missing_combo->addItem(tr("Pronounce them with espeak-ng"), QStringLiteral("espeak"));
	m_missing_combo->setToolTip(tr("Words that are neither in the dictionary nor in your entries"));
	{
		int index = m_missing_combo->findData(settings.value("align/missing_words", "type").toString());
		m_missing_combo->setCurrentIndex(index < 0 ? 0 : index);
	}
	auto *missing_row = new QHBoxLayout;
	auto *missing_label = new QLabel(tr("Missing words:"), this);
	missing_row->addWidget(missing_label);
	missing_row->addWidget(m_missing_combo, 1);
	dict_field->addLayout(missing_row);
	if (!espeak)
	{
		missing_label->hide();
		m_missing_combo->hide();
	}
	connect(m_missing_combo, &QComboBox::currentIndexChanged, this, &AlignDialog::onInputChanged);
	source_form->addRow(tr("Dictionary:"), dict_field);

	// espeak-ng language: used without a dictionary, or for the words missing from it.
	m_language_combo = new QComboBox(this);
	m_language_hint = new QLabel(this);
	m_language_hint->setWordWrap(true);
	m_language_hint->setTextFormat(Qt::RichText);
	Theme::setTone(m_language_hint, TextTone::Hint);
	if (espeak)
	{
		fillLanguageCombo(m_language_combo);
		auto *language_field = new QVBoxLayout;
		language_field->addWidget(m_language_combo);
		language_field->addWidget(m_language_hint);
		source_form->addRow(tr("Language:"), language_field);
	}
	else
	{
		m_language_combo->hide();
		m_language_hint->hide();
	}

	m_user_dict_edit = new QLineEdit(settings.value("align/user_dictionary", defaultUserDictionary()).toString(), this);
	m_user_dict_edit->setToolTip(tr("Pronunciations you enter for unknown words are saved here and used first"));
	source_form->addRow(tr("Your entries:"), m_user_dict_edit);

	// Phonemic transcription: the words of the word layer can be taken from an orthographic layer.
	m_word_labels_combo = new QComboBox(this);
	m_word_labels_combo->addItem(tr("None (IPA words)"), QString());
	const auto saved_labels = settings.value("align/word_labels").toString();
	if (m_annot)
	{
		for (intptr_t i = 0; i < m_annot->layer_count(); i++)
			if (!m_annot->layer_has_instants(i))
				m_word_labels_combo->addItem(QString("%1. %2").arg(i + 1).arg(qstr(m_annot->get_layer_label(i))),
				                             qstr(m_annot->get_layer_label(i)));
		int index = saved_labels.isEmpty() ? -1 : m_word_labels_combo->findData(saved_labels);
		m_word_labels_combo->setCurrentIndex(index < 0 ? 0 : index);
	}
	else
	{
		// Batch mode: a layer name, looked up in each annotation.
		m_word_labels_combo->setEditable(true);
		for (int i = 0; m_layer_name_combo && i < m_layer_name_combo->count(); i++)
			m_word_labels_combo->addItem(m_layer_name_combo->itemText(i), m_layer_name_combo->itemText(i));
		if (!saved_labels.isEmpty()) m_word_labels_combo->setCurrentText(saved_labels);
	}
	m_word_labels_combo->setToolTip(tr("Orthographic layer whose words label the word layer"));
	auto *labels_field = new QVBoxLayout;
	labels_field->addWidget(m_word_labels_combo);
	auto *labels_hint = new QLabel(tr("<small>For each interval with as many orthographic words as IPA words, the word "
	                                  "layer shows the orthographic words, in the same order. A layer made by "
	                                  "<i>Phonetize transcription</i> from this layer always matches.</small>"), this);
	labels_hint->setWordWrap(true);
	labels_hint->setTextFormat(Qt::RichText);
	Theme::setTone(labels_hint, TextTone::Hint);
	labels_field->addWidget(labels_hint);
	source_form->addRow(tr("Word labels:"), labels_field);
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

	// Phone map: which model tokens each phone of the transcription is aligned with. One that goes with the
	// dictionary (same name, .phonemap) is filled in when the dictionary is chosen.
	auto *map_row = new QHBoxLayout;
	m_phone_map_edit = new QLineEdit(settings.value("align/phone_map").toString(), this);
	m_phone_map_edit->setPlaceholderText(tr("None: each phone is aligned with the model's own symbol"));
	m_phone_map_edit->setToolTip(tr("Tokens of the model to align each phone with, e.g. Quebec French ɜ with a, aɪ or ɛ. "
	                                "The phone layer keeps the transcription's symbols."));
	auto *map_button = new QPushButton(tr("Browse..."), this);
	map_row->addWidget(m_phone_map_edit);
	map_row->addWidget(map_button);
	connect(map_button, &QPushButton::clicked, this, &AlignDialog::onBrowsePhoneMap);
	model_form->addRow(tr("Phone map:"), map_row);
	{
		auto dict = m_dict_edit->text().trimmed();
		m_auto_phone_map = qstr(ForcedAligner::default_phone_map(pstr(dict)));
		if (settings.value("align/phone_map").isNull() && !m_auto_phone_map.isEmpty())
			m_phone_map_edit->setText(m_auto_phone_map);
	}
	connect(m_dict_edit, &QLineEdit::textChanged, this, &AlignDialog::onDictionaryChanged);
	layout->addWidget(model_box);

	// --- Output ---
	auto *out_box = new QGroupBox(tr("Result"), this);
	auto *out_form = new QFormLayout(out_box);
	m_word_layer_edit = new QLineEdit(settings.value("align/word_layer", tr("words")).toString(), this);
	m_phone_layer_edit = new QLineEdit(settings.value("align/phone_layer", tr("phones")).toString(), this);

	// Layers with one item per word (those of "Tag parts of speech"), copied onto the aligned words.
	QString default_tags;
	{
		auto t = Tagger::saved_options();
		QStringList names;
		if (t.pos) names << qstr(t.pos_layer);
		if (t.lemma) names << qstr(t.lemma_layer);
		if (t.features) names << qstr(t.features_layer);
		default_tags = names.join(' ');
	}
	auto *tags_row = new QHBoxLayout;
	m_tags_check = new QCheckBox(tr("Tag the words with:"), this);
	m_tags_edit = new QLineEdit(settings.value("align/tag_layers", default_tags).toString(), this);
	m_tags_edit->setToolTip(tr("Names of layers with one item per word of the transcription, separated by spaces"));
	bool tags_on = settings.value("align/tags", false).toBool();
	if (!settings.contains("align/tags") && m_annot)
	{
		// The first time, on if the annotation has one of these layers (it was tagged).
		for (auto &name : m_tags_edit->text().split(' ', Qt::SkipEmptyParts))
			for (intptr_t i = 0; i < m_annot->layer_count(); i++)
				if (!m_annot->layer_has_instants(i) && qstr(m_annot->get_layer_label(i)) == name) tags_on = true;
	}
	m_tags_check->setChecked(tags_on);
	tags_row->addWidget(m_tags_check);
	tags_row->addWidget(m_tags_edit, 1);
	// In the field of the word layer: QFormLayout measures word-wrapped text in a row without a label at the wrong
	// width, which leaves blank space around it.
	auto *tags_field = new QVBoxLayout;
	tags_field->addWidget(m_word_layer_edit);
	tags_field->addLayout(tags_row);
	if (m_annot)
	{
		// Said here rather than after alignment: without these layers, the words cannot be tagged.
		m_tags_status = new QLabel(this);
		m_tags_status->setWordWrap(true);
		m_tags_status->setTextFormat(Qt::RichText);
		Theme::setTone(m_tags_status, TextTone::Warning);
		tags_field->addWidget(m_tags_status);
		connect(m_tags_edit, &QLineEdit::textChanged, this, &AlignDialog::updateTagStatus);
		connect(m_tags_check, &QCheckBox::toggled, this, &AlignDialog::updateTagStatus);
	}
	auto *tags_hint = new QLabel(tr("<small>Layers with one item per word of the transcription, such as those made by "
	                                "<b>Tag parts of speech</b> (<i>pos</i>, <i>lemma</i>, <i>morph</i>): each gets a "
	                                "layer with the intervals of the word layer (<i>words-pos</i>...), each word "
	                                "with its item. Layers missing from an annotation are skipped.</small>"), this);
	tags_hint->setWordWrap(true);
	tags_hint->setTextFormat(Qt::RichText);
	Theme::setTone(tags_hint, TextTone::Hint);
	tags_field->addWidget(tags_hint);
	out_form->addRow(tr("Word layer:"), tags_field);
	connect(m_tags_check, &QCheckBox::toggled, m_tags_edit, &QWidget::setEnabled);
	m_tags_edit->setEnabled(m_tags_check->isChecked());
	updateTagStatus();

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
	dialog_layout->addWidget(buttons);

	onInputChanged();

	// Open at the size of the content, within the screen; on a smaller screen, the content scrolls.
	fitDialogToContent(this, 560);
}

void AlignDialog::fillLanguageCombo(QComboBox *combo)
{
	try
	{
		for (auto &lang : g2p::languages())
			combo->addItem(QString("%1 (%2)").arg(QString::fromStdString(lang.name), QString::fromStdString(lang.code)),
			               QString::fromStdString(lang.code));
	}
	catch (std::exception &) { }
	// Last choice, or the language of the system the first time (e.g. fr_FR -> fr-fr, en_US -> en-us; otherwise
	// English).
	QSettings settings;
	auto code = settings.value("align/language").toString();
	if (code.isEmpty() || combo->findData(code) < 0)
	{
		auto sys = QLocale::system().name().toLower().replace('_', '-');
		code = combo->findData(sys) >= 0 ? sys : sys.section('-', 0, 0);
		if (combo->findData(code) < 0) code = QStringLiteral("en-us");
	}
	int index = combo->findData(code);
	combo->setCurrentIndex(index < 0 ? 0 : index);
	combo->setMaxVisibleItems(20);
}

QString AlignDialog::defaultUserDictionary()
{
	auto dir = qstr(Settings::settings_directory());
	return QDir(dir).filePath(QStringLiteral("pronunciations.dict"));
}

void AlignDialog::onInputChanged()
{
	const bool dict = m_ortho_radio->isChecked();
	const bool espeak = m_espeak_radio->isChecked();
	const bool language = usesLanguage();
	m_dict_edit->setEnabled(dict);
	m_dict_button->setEnabled(dict);
	m_missing_combo->setEnabled(dict);
	m_user_dict_edit->setEnabled(dict || espeak);
	m_language_combo->setEnabled(language);
	m_language_hint->setVisible(espeak && m_language_combo->isVisibleTo(this));
	m_language_hint->setText(tr("<small>Every word is pronounced by espeak-ng in this language, except those in "
	                            "your entries. Check the result: espeak-ng gives one standard pronunciation per word, "
	                            "and spells out abbreviations and some hesitations (<i>hm</i>, <i>mm</i>).</small>"));
	m_word_labels_combo->setEnabled(m_phones_radio->isChecked());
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

void AlignDialog::onBrowsePhoneMap()
{
	auto current = m_phone_map_edit->text().trimmed();
	auto start = QFileInfo(current.isEmpty() ? m_dict_edit->text().trimmed() : current).absolutePath();
	auto path = QFileDialog::getOpenFileName(this, tr("Select phone map"), start,
	                                         tr("Phone map (*.phonemap *.txt);;All files (*)"));
	if (!path.isEmpty()) m_phone_map_edit->setText(path);
}

void AlignDialog::onDictionaryChanged()
{
	// Follow the dictionary unless the user chose another phone map.
	auto current = m_phone_map_edit->text().trimmed();
	auto suggested = qstr(ForcedAligner::default_phone_map(pstr(m_dict_edit->text().trimmed())));
	if (current.isEmpty() || current == m_auto_phone_map)
		m_phone_map_edit->setText(suggested);
	m_auto_phone_map = suggested;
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
	if (auto map = m_phone_map_edit->text().trimmed(); !map.isEmpty() && !QFileInfo(map).isFile())
	{
		QMessageBox::warning(this, windowTitle(), tr("The phone map does not exist:\n%1\n\n"
		                                             "Select another file, or clear the field to use none.").arg(map));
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
	if (m_word_layer_edit->text().trimmed().isEmpty() || m_phone_layer_edit->text().trimmed().isEmpty())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please give a name to the word and phone layers."));
		return;
	}
	if (m_tags_check->isChecked() && m_tags_edit->text().trimmed().isEmpty())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please give the names of the layers whose items tag the words."));
		return;
	}
	if (auto missing = missingTagLayers(); !missing.isEmpty())
	{
		const bool none = missing.size() == m_tags_edit->text().split(' ', Qt::SkipEmptyParts).size();
		QMessageBox box(QMessageBox::Warning, windowTitle(),
			missing.size() == 1
				? tr("This annotation has no layer named %1, so the words cannot be tagged with it.").arg(missing[0])
				: tr("This annotation has no layers named %1, so the words cannot be tagged with them.").arg(joinNames(missing)),
			QMessageBox::NoButton, this);
		box.setInformativeText(tr("Tag the transcription first with Manage layers > Tag parts of speech, then align it."));
		auto *go = box.addButton(none ? tr("Align without tags") : tr("Align with the other layers"), QMessageBox::AcceptRole);
		box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		if (box.clickedButton() != go)
			return;
	}
	saveSettings();
	QDialog::accept();
}

void AlignDialog::saveSettings() const
{
	QSettings s;
	s.setValue("align/model_path", m_model_edit->text().trimmed());
	s.setValue("align/input", m_phones_radio->isChecked() ? "phones" : m_espeak_radio->isChecked() ? "espeak" : "dictionary");
	s.setValue("align/dictionary", m_dict_edit->text().trimmed());
	if (ForcedAligner::espeak_available())
	{
		s.setValue("align/language", m_language_combo->currentData().toString());
		s.setValue("align/missing_words", m_missing_combo->currentData().toString());
	}
	s.setValue("align/word_labels", selectedWordLabels());
	s.setValue("align/user_dictionary", m_user_dict_edit->text().trimmed());
	s.setValue("align/phone_map", m_phone_map_edit->text().trimmed());
	s.setValue("align/word_layer", m_word_layer_edit->text().trimmed());
	s.setValue("align/tags", m_tags_check->isChecked());
	s.setValue("align/tag_layers", m_tags_edit->text().simplified());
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
	o.input = m_phones_radio->isChecked() ? ForcedAligner::Input::Phones
	        : m_espeak_radio->isChecked() ? ForcedAligner::Input::Espeak : ForcedAligner::Input::Dictionary;
	o.dictionary_path = pstr(m_dict_edit->text().trimmed());
	// The language is only used without a dictionary, or with one if espeak-ng suggests or pronounces missing words.
	if (usesLanguage() && ForcedAligner::espeak_available())
		o.language = pstr(m_language_combo->currentData().toString());
	o.espeak_fallback = m_missing_combo->currentData().toString() == QStringLiteral("espeak");
	o.user_dictionary_path = pstr(m_user_dict_edit->text().trimmed());
	o.phone_map_path = pstr(m_phone_map_edit->text().trimmed());
	o.word_layer = pstr(m_word_layer_edit->text().trimmed());
	if (m_tags_check->isChecked())
		for (auto &name : m_tags_edit->text().split(' ', Qt::SkipEmptyParts))
			o.tag_layers.push_back(pstr(name));
	o.phone_layer = pstr(m_phone_layer_edit->text().trimmed());
	o.review_layer = pstr(m_review_layer_edit->text().trimmed());
	o.pauses = m_pauses_check->isChecked();
	o.params.refine = m_refine_check->isChecked();
	o.mark_low_confidence = m_review_check->isChecked();
	o.confidence_threshold = m_threshold_spin->value();
	return o;
}

bool AlignDialog::usesLanguage() const
{
	return m_espeak_radio->isChecked() ||
	       (m_ortho_radio->isChecked() && m_missing_combo->currentData().toString() != QStringLiteral("type"));
}

QString AlignDialog::selectedWordLabels() const
{
	if (m_annot)
		return m_word_labels_combo->currentData().toString();
	// Batch mode: the combo box is editable, and text typed by the user has no item data.
	auto text = m_word_labels_combo->currentText().trimmed();
	return text == m_word_labels_combo->itemText(0) ? QString() : text;
}

QStringList AlignDialog::missingTagLayers() const
{
	QStringList missing;
	if (!m_annot || !m_tags_check->isChecked())
		return missing;
	for (auto &name : m_tags_edit->text().split(' ', Qt::SkipEmptyParts))
	{
		bool found = false;
		for (intptr_t i = 0; i < m_annot->layer_count() && !found; i++)
			found = !m_annot->layer_has_instants(i) && qstr(m_annot->get_layer_label(i)) == name;
		if (!found) missing << name;
	}
	return missing;
}

void AlignDialog::updateTagStatus()
{
	if (!m_tags_status) return;
	auto missing = missingTagLayers();
	m_tags_status->setVisible(!missing.isEmpty());
	if (!missing.isEmpty())
		m_tags_status->setText((missing.size() == 1
			? tr("<small>This annotation has no layer named %1: tag the transcription first with <b>Tag parts of "
			     "speech</b>.</small>")
			: tr("<small>This annotation has no layers named %1: tag the transcription first with <b>Tag parts of "
			     "speech</b>.</small>")).arg(joinNames(missing).toHtmlEscaped()));
}

QString AlignDialog::wordLabelsLayer() const
{
	return m_phones_radio->isChecked() ? selectedWordLabels() : QString();
}

intptr_t AlignDialog::sourceLayer() const
{
	if (!m_layer_combo || m_layer_combo->currentIndex() < 0) return -1;
	return m_layer_indices[size_t(m_layer_combo->currentIndex())];
}

void AlignDialog::preselectAnnotations(const Array<Handle<Annotation>> &annots)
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
