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
	model_row->addWidget(makeHelpButton(tr("Help on choosing a model"), QStringLiteral("speech#transcribe-audio")));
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

	// --- Layer label ---
	m_layer_edit = new QLineEdit(this);
	m_layer_edit->setText(tr("transcription"));
	form->addRow(tr("Layer name:"), m_layer_edit);

	layout->addLayout(form);

	// --- Pause detection (settings shared with the Find silences dialog) ---
	m_pauses_group = new QGroupBox(tr("Detect pauses"), this);
	m_pauses_group->setCheckable(true);
	m_pauses_group->setToolTip(
		tr("Find the stretches of speech between pauses. With the speech detection (Silero) method, "
		   "only those are passed to whisper, which reduces text invented during pauses."));
	auto *pauses_layout = new QVBoxLayout(m_pauses_group);

	m_split_at_pauses_check = new QCheckBox(tr("Split transcription at pauses"), m_pauses_group);
	m_split_at_pauses_check->setToolTip(
		tr("Give the transcription one interval per stretch of speech between two pauses (one "
		   "word per interval for a word list). When unchecked, intervals follow whisper's own "
		   "segments, which often run over several pauses."));
	auto *split_row = new QHBoxLayout;
	split_row->addWidget(m_split_at_pauses_check);
	split_row->addStretch(1);
	split_row->addWidget(makeHelpButton(tr("Help on transcription and pauses"), QStringLiteral("speech#transcribe-pauses")));
	pauses_layout->addLayout(split_row);

	auto *pause_layer_row = new QHBoxLayout;
	m_pause_layer_check = new QCheckBox(tr("Add a speech/silence layer named"), m_pauses_group);
	m_pause_layer_check->setToolTip(
		tr("Add a second layer marking the stretches of speech and the pauses, labelled with the "
		   "speech and silence labels below."));
	m_pause_layer_edit = new QLineEdit(m_pauses_group);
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
		if (m_pauses_group->isChecked() && !m_detection->validate(this))
			return;
		if (m_pauses_group->isChecked() && m_pause_layer_check->isChecked() &&
		    m_pause_layer_edit->text().trimmed() == m_layer_edit->text().trimmed())
		{
			QMessageBox::warning(this, tr("Transcribe"),
				tr("The transcription layer and the speech/silence layer must have different names."));
			return;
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

	// "transcribe/vad" was the setting's name when only Silero was available.
	m_pauses_group->setChecked(settings.value("transcribe/detect_pauses",
	                                          settings.value("transcribe/vad", false)).toBool());
	m_split_at_pauses_check->setChecked(settings.value("transcribe/split_at_pauses", true).toBool());
	m_pause_layer_check->setChecked(settings.value("transcribe/pause_layer",
	                                               settings.value("transcribe/vad_speech_layer", true)).toBool());
	m_pause_layer_edit->setText(settings.value("transcribe/pause_layer_name", tr("pauses")).toString());
	m_pause_layer_edit->setEnabled(m_pause_layer_check->isChecked());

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

void TranscribeDialog::setSound(const Handle<Sound> &sound)
{
	for (intptr_t i = 0; i < m_sounds.size(); i++)
		if (m_sounds[i].get() == sound.get())
			m_sound_combo->setCurrentIndex(int(i));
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
	settings.setValue("transcribe/detect_pauses",    m_pauses_group->isChecked());
	settings.setValue("transcribe/split_at_pauses",  m_split_at_pauses_check->isChecked());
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

	auto label = m_layer_edit->text().trimmed();
	if (label.isEmpty()) label = QStringLiteral("transcription");
	opts.layer_label = String(label.toUtf8().constData());

	opts.detect_pauses   = m_pauses_group->isChecked();
	opts.pauses          = m_detection->options();
	opts.split_at_pauses = m_split_at_pauses_check->isChecked();
	opts.pause_layer     = m_pause_layer_check->isChecked();

	auto pause_label = m_pause_layer_edit->text().trimmed();
	if (pause_label.isEmpty()) pause_label = QStringLiteral("pauses");
	opts.pause_layer_label = String(pause_label.toUtf8().constData());

	return opts;
}

} // namespace phonometrica
