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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QVBoxLayout>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QSettings>
#include <QMessageBox>
#include <QFileInfo>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QToolButton>
#include <phon/gui/pause_detection_widget.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Silero VAD model shipped with Phonometrica (see phon/third_party/whisper/models/README.md).
// Keep in sync with PHON_VAD_MODEL_FILE in the top-level CMakeLists.txt.
static const char *VAD_MODEL_FILE = "ggml-silero-v6.2.0.bin";

// Settings live under "pause_detection/". Before this widget existed, "Find silences" and
// "Transcribe" stored their own settings; use those as defaults so nobody loses their choices.
static QVariant load_setting(const QSettings &settings, const char *key, const char *legacy_key, const QVariant &def)
{
	auto full_key = QStringLiteral("pause_detection/") + QLatin1String(key);
	if (settings.contains(full_key))
		return settings.value(full_key);
	if (legacy_key && settings.contains(QLatin1String(legacy_key)))
		return settings.value(QLatin1String(legacy_key));
	return def;
}

static String from_qstring(const QString &s)
{
	return String(s.toUtf8().constData());
}


// Settings of each method are laid out in a 2x2 grid of label/field pairs, which is much more
// compact than one setting per row: threshold and padding on the first row, the two minimum
// durations on the second.
static QGridLayout *make_grid(QWidget *page)
{
	auto *grid = new QGridLayout(page);
	grid->setContentsMargins(0, 0, 0, 0);
	grid->setColumnStretch(1, 1);
	grid->setColumnStretch(3, 1);
	grid->setHorizontalSpacing(8);
	return grid;
}

static void add_to_grid(QGridLayout *grid, int row, int col, const QString &label, QWidget *field)
{
	auto *lbl = new QLabel(label, field->parentWidget());
	lbl->setBuddy(field);
	lbl->setToolTip(field->toolTip());
	// Leave some room between the two columns.
	if (col == 1) lbl->setContentsMargins(10, 0, 0, 0);
	grid->addWidget(lbl, row, 2 * col);
	grid->addWidget(field, row, 2 * col + 1);
}

PauseDetectionWidget::PauseDetectionWidget(QWidget *parent) :
	QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	// Dialogs embedding this panel contain word-wrapped text, for which Qt computes the height at
	// the narrowest width, leaving a gap once shown at the real width. A realistic minimum width
	// keeps the two in line.
	setMinimumWidth(440);

	// --- Method ---
	auto *method_form = new QFormLayout;
	auto *method_row = new QHBoxLayout;
	m_method_combo = new QComboBox(this);
	const QString silero_help = tr("Neural speech detector: works well on most recordings without tuning, but "
	                               "may miss most of the speech in heavily processed (e.g. denoised) audio.");
	const QString intensity_help = tr("Praat-style detection based on intensity: robust to processed audio, but "
	                                  "the silence threshold usually needs adjusting for each recording.");
	if (SpeechDetector::silero_available())
	{
		m_method_combo->addItem(tr("Speech detection (Silero)"), int(SpeechDetector::Method::Silero));
		m_method_combo->setItemData(m_method_combo->count() - 1, silero_help, Qt::ToolTipRole);
	}
	m_method_combo->addItem(tr("Intensity threshold"), int(SpeechDetector::Method::Intensity));
	m_method_combo->setItemData(m_method_combo->count() - 1, intensity_help, Qt::ToolTipRole);

	auto *method_help = new QToolButton(this);
	method_help->setIcon(Theme::icon(":/icons/circle-help.svg"));
	method_help->setToolTip(tr("Help on pause detection"));
	method_help->setAutoRaise(true);
	connect(method_help, &QToolButton::clicked, this, [this]() {
		HelpBrowser::showPage(QStringLiteral("speech#pause-detection"), this);
	});

	method_row->addWidget(m_method_combo, 1);
	method_row->addWidget(method_help);
	method_form->addRow(tr("Method:"), method_row);
	layout->addLayout(method_form);

	// --- Parameters (one page per method) ---
	m_stack = new QStackedWidget(this);

	auto *silero_page = new QWidget(m_stack);
	auto *silero_grid = make_grid(silero_page);

	m_vad_threshold_spin = new QDoubleSpinBox(silero_page);
	m_vad_threshold_spin->setRange(0.05, 0.95);
	m_vad_threshold_spin->setSingleStep(0.05);
	m_vad_threshold_spin->setDecimals(2);
	m_vad_threshold_spin->setToolTip(
		tr("Probability above which a frame counts as speech. Lower it if speech is being missed."));
	add_to_grid(silero_grid, 0, 0, tr("Speech threshold:"), m_vad_threshold_spin);

	m_vad_min_silence_spin = new QSpinBox(silero_page);
	m_vad_min_silence_spin->setRange(0, 2000);
	m_vad_min_silence_spin->setSingleStep(50);
	m_vad_min_silence_spin->setSuffix(tr(" ms"));
	m_vad_min_silence_spin->setToolTip(
		tr("Silences shorter than this do not end a stretch of speech. Raise it (e.g. to 200 ms) "
		   "for longer stretches between pauses."));
	add_to_grid(silero_grid, 1, 0, tr("Minimum pause:"), m_vad_min_silence_spin);

	m_vad_min_speech_spin = new QSpinBox(silero_page);
	m_vad_min_speech_spin->setRange(0, 2000);
	m_vad_min_speech_spin->setSingleStep(50);
	m_vad_min_speech_spin->setSuffix(tr(" ms"));
	m_vad_min_speech_spin->setToolTip(
		tr("Stretches of speech shorter than this are ignored. Lower it to keep short "
		   "backchannels such as \"mh\" or \"oui\"."));
	add_to_grid(silero_grid, 1, 1, tr("Minimum speech:"), m_vad_min_speech_spin);

	m_vad_padding_spin = new QSpinBox(silero_page);
	m_vad_padding_spin->setRange(0, 500);
	m_vad_padding_spin->setSingleStep(10);
	m_vad_padding_spin->setSuffix(tr(" ms"));
	m_vad_padding_spin->setToolTip(tr("Extra audio kept on each side of every stretch of speech."));
	add_to_grid(silero_grid, 0, 1, tr("Padding:"), m_vad_padding_spin);

	m_stack->addWidget(silero_page);

	auto *intensity_page = new QWidget(m_stack);
	auto *intensity_grid = make_grid(intensity_page);

	m_silence_threshold_spin = new QDoubleSpinBox(intensity_page);
	m_silence_threshold_spin->setRange(-60.0, 0.0);
	m_silence_threshold_spin->setDecimals(1);
	m_silence_threshold_spin->setSingleStep(1.0);
	m_silence_threshold_spin->setSuffix(tr(" dB"));
	m_silence_threshold_spin->setToolTip(
		tr("Level below the peak short-term power at or below which a frame is considered silent. "
		   "Lower (more negative) values are more lenient — more audio counts as speech."));
	add_to_grid(intensity_grid, 0, 0, tr("Silence threshold:"), m_silence_threshold_spin);

	m_min_silence_spin = new QDoubleSpinBox(intensity_page);
	m_min_silence_spin->setRange(0.05, 5.0);
	m_min_silence_spin->setDecimals(2);
	m_min_silence_spin->setSingleStep(0.05);
	m_min_silence_spin->setSuffix(tr(" s"));
	m_min_silence_spin->setToolTip(
		tr("Shortest silent stretch that splits the audio into separate regions. "
		   "Silences shorter than this are absorbed into surrounding speech — this prevents "
		   "splits on plosive closures and short intra-word gaps."));
	add_to_grid(intensity_grid, 1, 0, tr("Minimum pause:"), m_min_silence_spin);

	m_min_speech_spin = new QDoubleSpinBox(intensity_page);
	m_min_speech_spin->setRange(0.05, 2.0);
	m_min_speech_spin->setDecimals(2);
	m_min_speech_spin->setSingleStep(0.05);
	m_min_speech_spin->setSuffix(tr(" s"));
	m_min_speech_spin->setToolTip(
		tr("Shortest isolated speech region to keep. Shorter runs are discarded as noise "
		   "(clicks, coughs, taps)."));
	add_to_grid(intensity_grid, 1, 1, tr("Minimum speech:"), m_min_speech_spin);

	m_padding_spin = new QDoubleSpinBox(intensity_page);
	m_padding_spin->setRange(0.0, 1.0);
	m_padding_spin->setDecimals(2);
	m_padding_spin->setSingleStep(0.05);
	m_padding_spin->setSuffix(tr(" s"));
	m_padding_spin->setToolTip(
		tr("Extra audio kept on each side of every detected speech region, so that plosive "
		   "bursts and offsets aren't clipped."));
	add_to_grid(intensity_grid, 0, 1, tr("Padding:"), m_padding_spin);

	m_stack->addWidget(intensity_page);

	// Tab through each grid row by row.
	QWidget::setTabOrder({ m_vad_threshold_spin, m_vad_padding_spin, m_vad_min_silence_spin, m_vad_min_speech_spin });
	QWidget::setTabOrder({ m_silence_threshold_spin, m_padding_spin, m_min_silence_spin, m_min_speech_spin });
	layout->addWidget(m_stack);

	// --- Labels ---
	auto *labels_form = new QFormLayout;

	m_speech_label_edit = new QLineEdit(this);
	m_speech_label_edit->setPlaceholderText(tr("(leave empty for no label)"));
	m_speech_label_edit->setToolTip(tr("Text to put in speech intervals. Leave empty "
	                                   "when you plan to fill in each interval by hand."));
	labels_form->addRow(tr("Speech label:"), m_speech_label_edit);

	m_silence_label_edit = new QLineEdit(this);
	m_silence_label_edit->setPlaceholderText(tr("(leave empty for no label)"));
	m_silence_label_edit->setToolTip(tr("Text to put in silent intervals (e.g. \"#\" or \"_\")."));
	labels_form->addRow(tr("Silence label:"), m_silence_label_edit);

	layout->addLayout(labels_form);

	auto update_method = [this, silero_help, intensity_help]() {
		bool silero = (method() == SpeechDetector::Method::Silero);
		m_stack->setCurrentIndex(silero ? 0 : 1);

		// Size the stack to the visible page only (QStackedWidget otherwise reserves room for
		// the largest page, leaving a gap under the shorter one).
		for (int i = 0; i < m_stack->count(); i++)
		{
			auto policy = (i == m_stack->currentIndex()) ? QSizePolicy::Preferred : QSizePolicy::Ignored;
			m_stack->widget(i)->setSizePolicy(QSizePolicy::Preferred, policy);
		}
		m_stack->adjustSize();
		m_method_combo->setToolTip(silero ? silero_help : intensity_help);
	};
	connect(m_method_combo, &QComboBox::currentIndexChanged, this, update_method);

	// --- Restore settings ---
	QSettings settings;

	auto default_method = SpeechDetector::silero_available() ? int(SpeechDetector::Method::Silero)
	                                                         : int(SpeechDetector::Method::Intensity);
	int idx = m_method_combo->findData(load_setting(settings, "method", nullptr, default_method).toInt());
	m_method_combo->setCurrentIndex(idx >= 0 ? idx : 0);

	m_vad_threshold_spin->setValue  (load_setting(settings, "vad_threshold",      "transcribe/vad_threshold",      0.5).toDouble());
	m_vad_min_silence_spin->setValue(load_setting(settings, "vad_min_silence_ms", "transcribe/vad_min_silence_ms", 100).toInt());
	m_vad_min_speech_spin->setValue (load_setting(settings, "vad_min_speech_ms",  "transcribe/vad_min_speech_ms",  250).toInt());
	m_vad_padding_spin->setValue    (load_setting(settings, "vad_padding_ms",     nullptr,                         30).toInt());

	m_silence_threshold_spin->setValue(load_setting(settings, "silence_threshold_db", "find_silences/silence_threshold_db", -25.0).toDouble());
	m_min_silence_spin->setValue      (load_setting(settings, "min_silence_duration", "find_silences/min_silence_duration", 0.20).toDouble());
	m_min_speech_spin->setValue       (load_setting(settings, "min_speech_duration",  "find_silences/min_speech_duration",  0.10).toDouble());
	m_padding_spin->setValue          (load_setting(settings, "speech_padding",       "find_silences/speech_padding",       0.10).toDouble());

	m_speech_label_edit->setText (load_setting(settings, "speech_label",  "find_silences/speech_label",  QStringLiteral("speech")).toString());
	m_silence_label_edit->setText(load_setting(settings, "silence_label", "find_silences/silence_label", QString()).toString());

	update_method();
}

SpeechDetector::Method PauseDetectionWidget::method() const
{
	return SpeechDetector::Method(m_method_combo->currentData().toInt());
}

SpeechDetector::Options PauseDetectionWidget::options() const
{
	SpeechDetector::Options opts;
	opts.method = method();

	if (opts.method == SpeechDetector::Method::Silero)
		opts.vad_model_path = from_qstring(findVadModel());
	opts.vad_threshold      = float(m_vad_threshold_spin->value());
	opts.vad_min_silence_ms = m_vad_min_silence_spin->value();
	opts.vad_min_speech_ms  = m_vad_min_speech_spin->value();
	opts.vad_padding_ms     = m_vad_padding_spin->value();

	opts.intensity.silence_threshold_db = m_silence_threshold_spin->value();
	opts.intensity.min_silence_duration = m_min_silence_spin->value();
	opts.intensity.min_speech_duration  = m_min_speech_spin->value();
	opts.intensity.speech_padding       = m_padding_spin->value();

	opts.speech_label  = from_qstring(m_speech_label_edit->text());
	opts.silence_label = from_qstring(m_silence_label_edit->text());

	return opts;
}

void PauseDetectionWidget::save() const
{
	QSettings settings;
	settings.beginGroup(QStringLiteral("pause_detection"));
	settings.setValue("method",               int(method()));
	settings.setValue("vad_threshold",        m_vad_threshold_spin->value());
	settings.setValue("vad_min_silence_ms",   m_vad_min_silence_spin->value());
	settings.setValue("vad_min_speech_ms",    m_vad_min_speech_spin->value());
	settings.setValue("vad_padding_ms",       m_vad_padding_spin->value());
	settings.setValue("silence_threshold_db", m_silence_threshold_spin->value());
	settings.setValue("min_silence_duration", m_min_silence_spin->value());
	settings.setValue("min_speech_duration",  m_min_speech_spin->value());
	settings.setValue("speech_padding",       m_padding_spin->value());
	settings.setValue("speech_label",         m_speech_label_edit->text());
	settings.setValue("silence_label",        m_silence_label_edit->text());
	settings.endGroup();
}

bool PauseDetectionWidget::validate(QWidget *parent) const
{
	if (method() == SpeechDetector::Method::Silero && findVadModel().isEmpty())
	{
		QMessageBox::warning(parent, parent->windowTitle(),
			tr("The speech detection model (%1) could not be found in the Phonometrica "
			   "installation. Choose the intensity threshold method instead.")
				.arg(QString::fromUtf8(VAD_MODEL_FILE)));
		return false;
	}
	return true;
}

QString PauseDetectionWidget::findVadModel()
{
	const QString appDir = QCoreApplication::applicationDirPath();
	const QString file = QString::fromUtf8(VAD_MODEL_FILE);
	QStringList candidates;

#if defined(Q_OS_MAC)
	// Phonometrica.app/Contents/MacOS -> Contents/Resources/models
	candidates << appDir + QStringLiteral("/../Resources/models/") + file;
#elif !defined(Q_OS_WIN)
	// Linux install: <prefix>/bin/phonometrica -> <prefix>/share/phonometrica/models
	candidates << appDir + QStringLiteral("/../share/phonometrica/models/") + file;
#endif
	// Windows install and build tree on every platform: <binary dir>/models
	candidates << appDir + QStringLiteral("/models/") + file;

	for (const QString &path : std::as_const(candidates))
	{
		QFileInfo fi(path);
		if (fi.exists() && fi.isFile())
			return fi.canonicalFilePath();
	}

	return {};
}

void PauseDetectionWidget::warnIfLittleSpeech(QWidget *parent, const QString &title, SpeechDetector::Method method,
                                              double speech_duration, double duration)
{
	if (method != SpeechDetector::Method::Silero || duration <= 0)
		return;

	const double ratio = speech_duration / duration;
	if (ratio >= 0.2)
		return;

	QMessageBox::warning(parent, title,
		tr("Speech detection found speech in only %1% of the recording (%2 s out of %3 s).\n\n"
		   "If the recording contains more speech than that, try again with a lower speech "
		   "threshold, or with the intensity threshold method, which copes better with heavily "
		   "processed (e.g. denoised) recordings.")
			.arg(int(ratio * 100 + 0.5))
			.arg(speech_duration, 0, 'f', 1)
			.arg(duration, 0, 'f', 1));
}

} // namespace phonometrica
