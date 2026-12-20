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
 * Created: 17/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QSettings>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QMenu>
#include <QToolButton>
#include <phon/gui/dialog_scroll.hpp>
#include <phon/gui/transcribe_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/model_download.hpp>
#include <phon/application/project.hpp>
#include <phon/application/speaker_embedder.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Curated subset of the languages whisper supports well. "auto" lets whisper detect.
struct LangEntry { const char *code; const char *label; };
static const LangEntry LANGUAGES[] = {
	{"auto", "Auto-detect"},
	{"en",   "English"},
	{"fr",   "French"},
	{"de",   "German"},
	{"es",   "Spanish"},
	{"it",   "Italian"},
	{"pt",   "Portuguese"},
	{"nl",   "Dutch"},
	{"ru",   "Russian"},
	{"pl",   "Polish"},
	{"tr",   "Turkish"},
	{"ar",   "Arabic"},
	{"ja",   "Japanese"},
	{"zh",   "Chinese"},
	{"ko",   "Korean"},
	{"hi",   "Hindi"},
	{"sv",   "Swedish"},
	{"da",   "Danish"},
	{"no",   "Norwegian"},
	{"fi",   "Finnish"},
	{"cs",   "Czech"},
	{"el",   "Greek"},
	{"he",   "Hebrew"},
	{"uk",   "Ukrainian"},
	{"vi",   "Vietnamese"},
	{"ca",   "Catalan"},
	{"ro",   "Romanian"},
};

// Models offered by "Download...": OpenAI's Whisper models (MIT license) in the ggml format of whisper.cpp, hosted by
// the whisper.cpp project on Hugging Face. Sizes and SHA-256 digests come from Hugging Face's file listing.
static const char *WHISPER_MODEL_BASE_URL = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/";

struct WhisperModel { const char *file; const char *description; qint64 size; const char *sha256; };
static const WhisperModel WHISPER_MODELS[] = {
	{"ggml-tiny.bin", QT_TRANSLATE_NOOP("TranscribeDialog", "fastest, least accurate"), 77691713,
	 "be07e048e1e599ad46341c8d2a135645097a538221678b7acdd1b1919c6e1b21"},
	{"ggml-base.bin", QT_TRANSLATE_NOOP("TranscribeDialog", "a good starting point"), 147951465,
	 "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe"},
	{"ggml-small.bin", nullptr, 487601967,
	 "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b"},
	{"ggml-medium.bin", nullptr, 1533763059,
	 "6c14d5adee5f86394037b4e4e8b59f1673b6cee10e3cf0b11bbdbee79c156208"},
	{"ggml-large-v3-turbo-q5_0.bin", QT_TRANSLATE_NOOP("TranscribeDialog", "close to large-v3, much faster"), 574041195,
	 "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"},
	{"ggml-large-v3-turbo.bin", nullptr, 1624555275,
	 "1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69"},
	{"ggml-large-v3.bin", QT_TRANSLATE_NOOP("TranscribeDialog", "most accurate, slowest"), 3095033483,
	 "64d182b440b98d5203c4f9bd541544d84c605196c4f7b845dfa11fb23594d1e2"},
};

static DownloadableModel whisperModel(const WhisperModel &w)
{
	DownloadableModel m;
	auto file = QString::fromLatin1(w.file);
	m.name = QStringLiteral("Whisper ") + file.mid(5).chopped(4); // "ggml-base.bin" -> "Whisper base"
	m.file_name = file;
	m.url = QUrl(QString::fromLatin1(WHISPER_MODEL_BASE_URL) + file);
	m.size = w.size;
	m.sha256 = w.sha256;
	m.source_url = QStringLiteral("https://github.com/openai/whisper");
	m.notice = QStringLiteral(
		"Speech recognition model by OpenAI, released under the MIT license, in the ggml format of\n"
		"whisper.cpp (https://github.com/ggml-org/whisper.cpp), as published by the whisper.cpp project.");
	m.licence_resource = QStringLiteral(":/licenses/MIT-Whisper.txt");
	return m;
}


// Where the speaker model's "Download..." fetches it from: the WeSpeaker ResNet34 (VoxCeleb) ONNX export converted with
// tools/convert_speaker_model.py, as an asset of a release of github.com/jeychenne/models. If the file is replaced,
// update SPEAKER_MODEL_SIZE and SPEAKER_MODEL_SHA256 too (sha256sum), and preferably publish it under a new tag so that
// older versions of Phonometrica still find the file they expect. The environment variable PHON_SPEAKER_MODEL_URL
// overrides it (a mirror, or a local copy for testing); the file must be the same. A file of the right size already in
// the models folder is used without downloading anything.
static const char *SPEAKER_MODEL_URL =
	"https://github.com/jeychenne/models/releases/download/speaker-v1/speaker-resnet34-f32.gguf";
static constexpr qint64 SPEAKER_MODEL_SIZE = 26526336;
static const char *SPEAKER_MODEL_SHA256 = "d8fc266c3e7bf688a22390bc5718b4d334282f4efbadf163a449edad3d27ed97";

static const int MAX_SPEAKERS = 8;

DownloadableModel TranscribeDialog::speakerModel()
{
	DownloadableModel m;
	m.name = QStringLiteral("WeSpeaker ResNet34 (GGUF, f32)");
	m.file_name = QString::fromUtf8(Transcriber::speaker_model_file());
	auto url = qEnvironmentVariable("PHON_SPEAKER_MODEL_URL");
	m.url = QUrl(url.isEmpty() ? QString::fromUtf8(SPEAKER_MODEL_URL) : url);
	m.size = SPEAKER_MODEL_SIZE;
	m.sha256 = SPEAKER_MODEL_SHA256;
	m.source_url = QStringLiteral("https://huggingface.co/Wespeaker/wespeaker-voxceleb-resnet34");
	m.notice = QStringLiteral(
		"Speaker embedding model by the WeSpeaker project (https://github.com/wenet-e2e/wespeaker): a ResNet34\n"
		"trained on VoxCeleb2, released under the Apache License, Version 2.0.\n\n"
		"This file is a modified version of the original model: its ONNX export (voxceleb_resnet34.onnx) was\n"
		"converted to the GGUF format, with 32-bit floating-point weights, by tools/convert_speaker_model.py from\n"
		"Phonometrica's source code (https://github.com/jeychenne/phonometrica); the constant subtracted from its\n"
		"output was folded into the bias of its last layer. Phonometrica uses it to separate speakers in\n"
		"transcriptions.");
	m.licence_resource = QStringLiteral(":/licenses/Apache-2.0.txt");
	return m;
}

TranscribeDialog::TranscribeDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Transcribe audio"));
	// The content scrolls when the screen is too small for it; the buttons stay visible below it.
	auto *dialog_layout = new QVBoxLayout(this);
	auto *layout = addScrollingContent(this, dialog_layout);
	auto *form = new QFormLayout;

	// --- Sound selection ---
	m_sound_combo = new QComboBox(this);
	m_sounds = Project::get()->get_sounds();
	for (intptr_t i = 0; i < m_sounds.size(); i++)
	{
		auto lbl = m_sounds[i]->browser_label();
		m_sound_combo->addItem(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	}
	form->addRow(tr("Sound file:"), m_sound_combo);

	// --- Model file ---
	auto *model_row = new QHBoxLayout;
	m_model_edit = new QLineEdit(this);
	m_model_edit->setPlaceholderText(tr("Path to ggml whisper model (e.g. ggml-base.bin)"));
	m_browse_button = new QPushButton(tr("Browse..."), this);
	model_row->addWidget(m_model_edit);
	model_row->addWidget(m_browse_button);
	if (Transcriber::available())
	{
		auto *download_button = new QPushButton(tr("Download..."), this);
		auto *menu = new QMenu(download_button);
		for (auto &w : WHISPER_MODELS)
		{
			auto model = whisperModel(w);
			auto text = QStringLiteral("%1 (%2)").arg(model.name.mid(8), ModelDownloadDialog::formatSize(w.size));
			if (w.description) text += QStringLiteral(": ") + tr(w.description);
			if (!ModelDownloadDialog::installedPath(model).isEmpty()) text += QStringLiteral(" \u2713");
			connect(menu->addAction(text), &QAction::triggered, this, [this, model]() { onDownloadModel(model); });
		}
		download_button->setMenu(menu);
		download_button->setToolTip(tr("Download a Whisper model (once; a model already downloaded is marked \u2713)"));
		model_row->addWidget(download_button);
	}
	model_row->addWidget(makeHelpButton(tr("Help on choosing a model"), QStringLiteral("speech/transcription")));
	auto *model_field = new QVBoxLayout;
	model_field->addLayout(model_row);
	connect(m_browse_button, &QPushButton::clicked, this, &TranscribeDialog::onBrowseModel);

	// Hint shown under the model field. setOpenExternalLinks routes the <a> through QDesktopServices.
	auto *download_label = new QLabel(
		tr("<small>Don't have a model? Download... fetches one of "
		   "<a href=\"https://github.com/openai/whisper\">OpenAI's Whisper</a> models (MIT license) from "
		   "<a href=\"https://huggingface.co/ggerganov/whisper.cpp/tree/main\">Hugging Face</a>; "
		   "<tt>base</tt> is a good starting point.</small>"),
		this);
	download_label->setTextFormat(Qt::RichText);
	download_label->setTextInteractionFlags(Qt::TextBrowserInteraction);
	download_label->setOpenExternalLinks(true);
	download_label->setWordWrap(true);
	// In the same field as the model: QFormLayout measures word-wrapped text in a row without a label at the wrong
	// width, which leaves blank space around it.
	model_field->addWidget(download_label);

	// Shown when the path does not lead to a file (e.g. the model was deleted).
	auto *model_status = new QLabel(this);
	model_status->setWordWrap(true);
	Theme::setTone(model_status, TextTone::Error);
	model_field->insertWidget(1, model_status); // right under the field, above the hint
	auto update_status = [this, model_status]() {
		auto path = m_model_edit->text().trimmed();
		bool missing = !path.isEmpty() && !QFileInfo(path).isFile();
		model_status->setVisible(missing);
		if (missing)
			model_status->setText(Transcriber::available()
				? tr("This file does not exist. Click Download... to get a model, or select another file.")
				: tr("This file does not exist. Please select another file."));
	};
	connect(m_model_edit, &QLineEdit::textChanged, this, update_status);
	update_status();
	form->addRow(tr("Model:"), model_field);

	// --- Language ---
	m_language_combo = new QComboBox(this);
	for (const auto &entry : LANGUAGES)
		m_language_combo->addItem(QString::fromUtf8(entry.label), QString::fromUtf8(entry.code));
	form->addRow(tr("Language:"), m_language_combo);

	// --- Hesitations ---
	m_hesitations_check = new QCheckBox(tr("Keep hesitations"), this);
	m_hesitations_check->setObjectName(QStringLiteral("keep_hesitations"));
	m_hesitations_check->setToolTip(
		tr("Write fillers such as \"euh\" or \"um\" where Whisper hears them. Available in English, French, German, "
		   "Spanish, Italian, Portuguese and Dutch."));
	auto *hesitations_row = new QHBoxLayout;
	hesitations_row->addWidget(m_hesitations_check);
	hesitations_row->addStretch(1);
	hesitations_row->addWidget(makeHelpButton(tr("Help on hesitations"), QStringLiteral("speech/transcription#transcribe-hesitations")));
	form->addRow(QString(), hesitations_row);

	// --- Layer label ---
	m_layer_edit = new QLineEdit(this);
	m_layer_edit->setText(tr("transcription"));
	auto *layer_field = new QVBoxLayout;
	layer_field->addWidget(m_layer_edit);
	m_speaker_hint = new QLabel(this);
	m_speaker_hint->setWordWrap(true);
	Theme::setTone(m_speaker_hint, TextTone::Hint);
	layer_field->addWidget(m_speaker_hint);
	form->addRow(tr("Layer name:"), layer_field);

	// --- Speakers ---
	m_speakers_spin = new QSpinBox(this);
	m_speakers_spin->setObjectName(QStringLiteral("speakers"));
	m_speakers_spin->setRange(1, MAX_SPEAKERS);
	m_speakers_spin->setToolTip(
		tr("With 2 or more, the speech is attributed to that many speakers and each speaker gets a transcription "
		   "layer, the one who speaks most first."));
	auto *speakers_row = new QHBoxLayout;
	speakers_row->addWidget(m_speakers_spin);
	speakers_row->addStretch(1);
	speakers_row->addWidget(makeHelpButton(tr("Help on separating speakers"), QStringLiteral("speech/transcription#transcribe-speakers")));
	if (!SpeakerEmbedder::available())
		m_speakers_spin->setEnabled(false);
	form->addRow(tr("Number of speakers:"), speakers_row);

	m_speaker_model_row = new QWidget(this);
	auto *speaker_model_layout = new QHBoxLayout(m_speaker_model_row);
	speaker_model_layout->setContentsMargins(0, 0, 0, 0);
	m_speaker_model_status = new QLabel(m_speaker_model_row);
	m_speaker_model_status->setObjectName(QStringLiteral("speaker_model_status"));
	m_speaker_model_status->setWordWrap(true);
	speaker_model_layout->addWidget(m_speaker_model_status, 1);
	if (SpeakerEmbedder::available())
	{
		m_speaker_download_button = new QPushButton(tr("Download..."), m_speaker_model_row);
		m_speaker_download_button->setToolTip(tr("Download the speaker model (once)"));
		connect(m_speaker_download_button, &QPushButton::clicked, this, &TranscribeDialog::onDownloadSpeakerModel);
		speaker_model_layout->addWidget(m_speaker_download_button);
	}
	form->addRow(tr("Speaker model:"), m_speaker_model_row);

	layout->addLayout(form);

	// --- Pause detection (settings shared with the Find silences dialog) ---
	m_pauses_group = new QGroupBox(tr("Detect pauses"), this);
	m_pauses_group->setObjectName(QStringLiteral("pauses"));
	m_pauses_group->setCheckable(true);
	m_pauses_group->setToolTip(
		tr("Find the stretches of speech between pauses. With the speech detection (Silero) method, "
		   "only those are passed to whisper, which reduces text invented during pauses."));
	auto *pauses_layout = new QVBoxLayout(m_pauses_group);

	// Shown only with several speakers, which lock the options below on.
	m_pauses_forced_hint = new QLabel(
		tr("<small>Always on with several speakers: they are told apart in the stretches of speech "
		   "between pauses.</small>"), m_pauses_group);
	m_pauses_forced_hint->setObjectName(QStringLiteral("pauses_forced_hint"));
	m_pauses_forced_hint->setWordWrap(true);
	Theme::setTone(m_pauses_forced_hint, TextTone::Hint);
	pauses_layout->addWidget(m_pauses_forced_hint);

	m_split_at_pauses_check = new QCheckBox(tr("Split transcription at pauses"), m_pauses_group);
	m_split_at_pauses_check->setObjectName(QStringLiteral("split_at_pauses"));
	m_split_at_pauses_check->setToolTip(
		tr("Give the transcription one interval per stretch of speech between two pauses (one "
		   "word per interval for a word list). When unchecked, intervals follow whisper's own "
		   "segments, which often run over several pauses."));
	auto *split_row = new QHBoxLayout;
	split_row->addWidget(m_split_at_pauses_check);
	split_row->addStretch(1);
	split_row->addWidget(makeHelpButton(tr("Help on transcription and pauses"), QStringLiteral("speech/transcription#transcribe-pauses")));
	pauses_layout->addLayout(split_row);

	auto *pause_layer_row = new QHBoxLayout;
	m_pause_layer_check = new QCheckBox(tr("Add a speech/silence layer named"), m_pauses_group);
	m_pause_layer_check->setToolTip(
		tr("Add a second layer marking the stretches of speech and the pauses, labelled with the "
		   "speech and silence labels below."));
	m_pause_layer_edit = new QLineEdit(m_pauses_group);
	m_pause_layer_edit->setObjectName(QStringLiteral("pause_layer_name"));
	pause_layer_row->addWidget(m_pause_layer_check);
	pause_layer_row->addWidget(m_pause_layer_edit, 1);
	pauses_layout->addLayout(pause_layer_row);
	connect(m_pause_layer_check, &QCheckBox::toggled, m_pause_layer_edit, &QLineEdit::setEnabled);

	m_detection = new PauseDetectionWidget(m_pauses_group);
	pauses_layout->addWidget(m_detection);

	layout->addWidget(m_pauses_group);

	// --- Info line ---
	auto *info = new QLabel(tr("The selected audio will be transcribed to an interval layer in a new annotation.\n"
	                           "Transcription runs locally; no data is sent over the network."), this);
	info->setWordWrap(true);
	Theme::setTone(info, TextTone::Hint);
	layout->addWidget(info);

	// --- Buttons ---
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, [this, buttons]() {
		// Validate before accepting.
		if (m_sounds.empty())
		{
			QMessageBox::warning(this, tr("Transcribe"),
				tr("There are no sound files in the project."));
			return;
		}
		auto model = m_model_edit->text().trimmed();
		if (model.isEmpty())
		{
			QMessageBox::warning(this, tr("Transcribe"),
				tr("Please select a whisper model file, or click Download... to get one."));
			return;
		}
		if (!QFileInfo(model).isFile())
		{
			QMessageBox::warning(this, tr("Transcribe"),
				tr("The model file does not exist:\n%1\n\nClick Download... to get a model, or select another file.")
					.arg(model));
			return;
		}
		const bool speakers = m_speakers_spin->value() > 1;
		const bool detect = speakers || m_pauses_group->isChecked();
		if (detect && !m_detection->validate(this))
			return;
		if (speakers && ModelDownloadDialog::installedPath(speakerModel()).isEmpty())
		{
			QMessageBox::warning(this, tr("Transcribe"),
				tr("Separating speakers needs the speaker model. Click Download... next to it to get it."));
			return;
		}
		if (detect && m_pause_layer_check->isChecked())
		{
			auto pause_name = m_pause_layer_edit->text().trimmed();
			auto names = speakers ? speakerLayerNames() : QStringList{ m_layer_edit->text().trimmed() };
			if (names.contains(pause_name))
			{
				QMessageBox::warning(this, tr("Transcribe"), speakers
					? tr("The speech/silence layer must have a different name from the speakers' layers.")
					: tr("The transcription layer and the speech/silence layer must have different names."));
				return;
			}
		}
		saveSettings();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	dialog_layout->addWidget(buttons);

	// Restore previous choices from QSettings.
	QSettings settings;
	auto saved_model = settings.value("transcribe/model_path").toString();
	if (saved_model.isEmpty() || !QFileInfo(saved_model).isFile())
	{
		// Nothing chosen yet, or the file was removed: use a model downloaded earlier, if any.
		for (auto &w : WHISPER_MODELS)
			if (auto path = ModelDownloadDialog::installedPath(whisperModel(w)); !path.isEmpty())
			{
				saved_model = QDir::toNativeSeparators(path);
				break;
			}
	}
	if (!saved_model.isEmpty())
		m_model_edit->setText(saved_model);

	auto saved_lang = settings.value("transcribe/language", "auto").toString();
	int idx = m_language_combo->findData(saved_lang);
	m_language_combo->setCurrentIndex(idx >= 0 ? idx : 0);
	m_hesitations_check->setChecked(settings.value("transcribe/keep_hesitations", true).toBool());

	// "transcribe/vad" was the setting's name when only Silero was available.
	m_pauses_group->setChecked(settings.value("transcribe/detect_pauses",
	                                          settings.value("transcribe/vad", false)).toBool());
	m_split_at_pauses_check->setChecked(settings.value("transcribe/split_at_pauses", true).toBool());
	m_pause_layer_check->setChecked(settings.value("transcribe/pause_layer",
	                                               settings.value("transcribe/vad_speech_layer", true)).toBool());
	m_pause_layer_edit->setText(settings.value("transcribe/pause_layer_name", tr("pauses")).toString());
	m_pause_layer_edit->setEnabled(m_pause_layer_check->isChecked());

	// The number of speakers is not remembered: it belongs to the recording, and the dialog always opens with one.
	m_detect_pauses_before = m_pauses_group->isChecked();
	m_split_before = m_split_at_pauses_check->isChecked();
	connect(m_speakers_spin, &QSpinBox::valueChanged, this, &TranscribeDialog::updateSpeakers);
	connect(m_layer_edit, &QLineEdit::textChanged, this, &TranscribeDialog::updateSpeakers);
	m_form = form;
	updateSpeakers();

	// Open at the size of the content, within the screen; on a smaller screen, the content scrolls.
	fitDialogToContent(this, 560);
}

QToolButton *TranscribeDialog::makeHelpButton(const QString &tooltip, const QString &page)
{
	auto *button = new QToolButton(this);
	button->setIcon(Theme::icon(":/icons/circle-help.svg"));
	button->setToolTip(tooltip);
	button->setAutoRaise(true);
	connect(button, &QToolButton::clicked, this, [this, page]() {
		HelpBrowser::showPage(page, this);
	});
	return button;
}

void TranscribeDialog::onBrowseModel()
{
	auto current = m_model_edit->text();
	auto start_dir = current.isEmpty() ? QDir::homePath() : QFileInfo(current).absolutePath();

	auto path = QFileDialog::getOpenFileName(this, tr("Select whisper model"),
	                                         start_dir, tr("Whisper model (*.bin);;All files (*)"));
	if (!path.isEmpty())
		m_model_edit->setText(path);
}

void TranscribeDialog::onDownloadModel(const DownloadableModel &model)
{
	auto path = ModelDownloadDialog::download(this, model);
	if (path.isEmpty()) return;
	m_model_edit->setText(QDir::toNativeSeparators(path));
	// Remember it even if this dialog is cancelled.
	QSettings().setValue("transcribe/model_path", m_model_edit->text());
}

QStringList TranscribeDialog::speakerLayerNames() const
{
	auto stem = m_layer_edit->text().trimmed();
	if (stem.isEmpty()) stem = QStringLiteral("transcription");
	QStringList names;
	for (int i = 1; i <= m_speakers_spin->value(); i++)
		names.append(QStringLiteral("%1 - %2%3").arg(stem, tr("Speaker "), QString::number(i)));
	return names;
}

void TranscribeDialog::updateSpeakers()
{
	const int k = m_speakers_spin->value();
	const bool speakers = k > 1;

	// Several speakers need the speech regions and the placement of words in them: "Detect pauses" and "Split
	// transcription at pauses" are forced on, and the user's own choices come back with a single speaker.
	if (speakers && m_pauses_group->isCheckable())
	{
		m_detect_pauses_before = m_pauses_group->isChecked();
		m_split_before = m_split_at_pauses_check->isChecked();
		m_pauses_group->setCheckable(false);
		m_pauses_group->setToolTip(tr("Pauses are always detected when speakers are separated: the speakers are told "
		                              "apart in the stretches of speech."));
		m_split_at_pauses_check->setChecked(true);
		m_split_at_pauses_check->setEnabled(false);
	}
	else if (!speakers && !m_pauses_group->isCheckable())
	{
		m_pauses_group->setCheckable(true);
		m_pauses_group->setChecked(m_detect_pauses_before);
		m_pauses_group->setToolTip(
			tr("Find the stretches of speech between pauses. With the speech detection (Silero) method, "
			   "only those are passed to whisper, which reduces text invented during pauses."));
		m_split_at_pauses_check->setChecked(m_split_before);
		m_split_at_pauses_check->setEnabled(true);
	}

	m_form->setRowVisible(m_speaker_model_row, speakers);
	if (speakers)
	{
		auto model = speakerModel();
		const bool installed = !ModelDownloadDialog::installedPath(model).isEmpty();
		m_speaker_model_status->setText(installed
			? tr("%1 (%2), downloaded \u2713").arg(model.name, ModelDownloadDialog::formatSize(model.size))
			: tr("Not downloaded yet (%1).").arg(ModelDownloadDialog::formatSize(model.size)));
		Theme::setTone(m_speaker_model_status, installed ? TextTone::Hint : TextTone::Error);
		if (m_speaker_download_button)
			m_speaker_download_button->setVisible(!installed);

		auto names = speakerLayerNames();
		auto shown = names.mid(0, 2).join(QStringLiteral(", "));
		if (names.size() > 2) shown += QStringLiteral(", \u2026");
		m_speaker_hint->setText(tr("<small>Layers: %1</small>").arg(shown.toHtmlEscaped()));
	}
	m_speaker_hint->setVisible(speakers);
	m_pauses_forced_hint->setVisible(speakers);
}

void TranscribeDialog::onDownloadSpeakerModel()
{
	ModelDownloadDialog::download(this, speakerModel());
	updateSpeakers();
}

void TranscribeDialog::setSound(const Handle<Sound> &sound)
{
	for (intptr_t i = 0; i < m_sounds.size(); i++)
	{
		if (m_sounds[i].get() == sound.get())
		{
			m_sound_combo->setCurrentIndex(int(i));
			return;
		}
	}

	// The sound of an open view may no longer be in the project: offer it anyway, rather than another sound.
	auto lbl = sound->browser_label();
	m_sounds.append(sound);
	m_sound_combo->addItem(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	m_sound_combo->setCurrentIndex(m_sound_combo->count() - 1);
	// Its name may be longer than the others.
	fitDialogToContent(this, 560);
}

Handle<Sound> TranscribeDialog::sound() const
{
	int idx = m_sound_combo->currentIndex();
	if (idx < 0 || m_sounds.empty())
		return Handle<Sound>();
	return m_sounds[idx];
}

void TranscribeDialog::saveSettings() const
{
	QSettings settings;
	settings.setValue("transcribe/model_path",       m_model_edit->text());
	settings.setValue("transcribe/language",         m_language_combo->currentData().toString());
	settings.setValue("transcribe/keep_hesitations", m_hesitations_check->isChecked());
	// With several speakers, "Detect pauses" and "Split transcription at pauses" are forced on: the user's own choices
	// are saved.
	const bool forced = !m_pauses_group->isCheckable();
	settings.setValue("transcribe/detect_pauses",    forced ? m_detect_pauses_before : m_pauses_group->isChecked());
	settings.setValue("transcribe/split_at_pauses",  forced ? m_split_before : m_split_at_pauses_check->isChecked());
	settings.remove("transcribe/speakers"); // saved by earlier versions, no longer used
	settings.setValue("transcribe/pause_layer",      m_pause_layer_check->isChecked());
	settings.setValue("transcribe/pause_layer_name", m_pause_layer_edit->text());
	m_detection->save();
}

Transcriber::Options TranscribeDialog::options() const
{
	Transcriber::Options opts;

	auto model_path = m_model_edit->text();
	opts.model_path = String(model_path.trimmed().toUtf8().constData());

	auto lang = m_language_combo->currentData().toString();
	opts.language = String(lang.toUtf8().constData());
	opts.keep_hesitations = m_hesitations_check->isChecked();

	auto label = m_layer_edit->text().trimmed();
	if (label.isEmpty()) label = QStringLiteral("transcription");
	opts.layer_label = String(label.toUtf8().constData());

	opts.n_speakers      = m_speakers_spin->value();
	opts.detect_pauses   = opts.n_speakers > 1 || m_pauses_group->isChecked();
	opts.pauses          = m_detection->options();
	opts.split_at_pauses = opts.n_speakers > 1 || m_split_at_pauses_check->isChecked();
	if (opts.n_speakers > 1)
	{
		opts.speaker_model_path = String(ModelDownloadDialog::installedPath(speakerModel()).toUtf8().constData());
		opts.speaker_prefix = String(tr("Speaker ").toUtf8().constData());
	}
	opts.pause_layer     = m_pause_layer_check->isChecked();

	auto pause_label = m_pause_layer_edit->text().trimmed();
	if (pause_label.isEmpty()) pause_label = QStringLiteral("pauses");
	opts.pause_layer_label = String(pause_label.toUtf8().constData());

	return opts;
}

} // namespace phonometrica
