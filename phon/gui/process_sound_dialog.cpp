/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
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

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>
#include <phon/gui/process_sound_dialog.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/dialog_scroll.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/application/project.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

namespace {

QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

String ustr(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

QString rateText(int rate)
{
	if (rate % 1000 == 0)
		return QObject::tr("%1 kHz").arg(rate / 1000);
	return QObject::tr("%1 kHz").arg(double(rate) / 1000, 0, 'g', 6);
}

QString channelText(int n)
{
	return n == 1 ? QObject::tr("mono") : n == 2 ? QObject::tr("stereo") : QObject::tr("%1 channels").arg(n);
}

QString soundName(const Sound &sound)
{
	return qstr(filesystem::base_name(sound.path()));
}

QString fileFilter(Sound::Format fmt)
{
	switch (fmt)
	{
		case Sound::Format::WAV:  return QObject::tr("WAV (*.wav)");
		case Sound::Format::AIFF: return QObject::tr("AIFF (*.aiff *.aif)");
		case Sound::Format::FLAC: return QObject::tr("FLAC (*.flac)");
		case Sound::Format::OGG:  return QObject::tr("Ogg Vorbis (*.ogg)");
#ifdef SF_FORMAT_MPEG
		case Sound::Format::MP3:  return QObject::tr("MP3 (*.mp3)");
#endif
	}
	return QObject::tr("Sound files (*)");
}

// Whether the runtime libsndfile can write the format.
bool runtimeSupports(Sound::Format fmt)
{
	try
	{
		auto ext = Sound::extension_for(fmt);
		(void) Sound::parse_format(ext.right(ext.size() - 1));
		return true;
	}
	catch (...)
	{
		return false;
	}
}

const int COMMON_RATES[] = { 8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000, 96000 };

// Settings of the last run, offered again next time (for this session).
struct LastSettings
{
	bool valid = false;
	bool average = true;
	double hum_frequency = 50, hum_max = 1000;
	int filter_type = int(speech::FilterType::HighPass);
	double f1 = 50, f2 = 8000;
	bool auto_transition = true;
	double transition = 100;
	double attenuation = 80;
	int rate = 16000;
	int format = int(Sound::Format::WAV);
	int gain_mode = int(GainSpec::Mode::Decibels);
	double gain_db = 6, peak_db = -1, intensity = 70;
};

LastSettings last_settings;

} // namespace


//----------------------------------------------------------------------------------------------------------------------

// Magnitude response of the filter on a logarithmic frequency axis, from 10 Hz to the Nyquist frequency.
class FilterResponsePlot final : public QWidget
{
public:

	explicit FilterResponsePlot(QWidget *parent) : QWidget(parent)
	{
		setMinimumSize(360, 150);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	}

	void setResponse(std::vector<double> freqs, std::vector<double> db, double nyquist, double attenuation,
	                 std::vector<double> cutoffs)
	{
		m_freqs = std::move(freqs);
		m_db = std::move(db);
		m_nyquist = nyquist;
		m_attenuation = attenuation;
		m_cutoffs = std::move(cutoffs);
		m_message.clear();
		update();
	}

	void setMessage(const QString &message)
	{
		m_freqs.clear();
		m_db.clear();
		m_message = message;
		update();
	}

	static constexpr double FMIN = 10;

protected:

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		auto text_color = Theme::color(ThemeRole::Text2);
		auto grid_color = Theme::color(ThemeRole::Border);

		p.fillRect(rect(), Theme::color(ThemeRole::Lane));
		QFontMetrics fm(font());
		const int left = fm.horizontalAdvance(QStringLiteral("-100 dB")) + 8, right = 10, top = 8;
		const int bottom = fm.height() + 6;
		QRectF area(left, top, width() - left - right, height() - top - bottom);

		if (m_db.empty() || !(m_nyquist > FMIN))
		{
			p.setPen(text_color);
			p.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, m_message);
			return;
		}

		const double ymax = 5, ymin = -std::max(60.0, std::ceil((m_attenuation + 20) / 20) * 20);
		auto x_of = [&](double f) {
			return area.left() + area.width() * std::log(std::max(f, FMIN) / FMIN) / std::log(m_nyquist / FMIN);
		};
		auto y_of = [&](double db) {
			db = std::clamp(db, ymin, ymax);
			return area.top() + area.height() * (ymax - db) / (ymax - ymin);
		};

		// Grid: every 20 dB; 1-2-5 frequencies.
		p.setPen(QPen(grid_color, 1));
		for (double db = 0; db >= ymin; db -= 20)
		{
			double y = y_of(db);
			p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
			p.setPen(text_color);
			p.drawText(QRectF(0, y - fm.height() / 2.0, left - 4, fm.height()), Qt::AlignRight | Qt::AlignVCenter,
			           QStringLiteral("%1 dB").arg(int(db)));
			p.setPen(QPen(grid_color, 1));
		}
		double last_label = -1e9;
		for (double decade = 10; decade < m_nyquist; decade *= 10)
		{
			for (double m : { 1.0, 2.0, 5.0 })
			{
				double f = decade * m;
				if (f < FMIN || f > m_nyquist) continue;
				double x = x_of(f);
				p.setPen(QPen(grid_color, 1));
				p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
				QString label = f >= 1000 ? QStringLiteral("%1k").arg(f / 1000) : QString::number(f);
				int w = fm.horizontalAdvance(label);
				if (x - w / 2.0 > last_label + 6 && x + w / 2.0 < width())
				{
					p.setPen(text_color);
					p.drawText(QPointF(x - w / 2.0, height() - 4), label);
					last_label = x + w / 2.0;
				}
			}
		}

		// The attenuation required, and the cutoff frequencies.
		QPen dashed(Theme::color(ThemeRole::Text3), 1, Qt::DashLine);
		p.setPen(dashed);
		double ya = y_of(-m_attenuation);
		p.drawLine(QPointF(area.left(), ya), QPointF(area.right(), ya));
		for (double f : m_cutoffs)
		{
			double x = x_of(f);
			p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
		}

		QPainterPath path;
		for (size_t i = 0; i < m_freqs.size(); i++)
		{
			QPointF pt(x_of(m_freqs[i]), y_of(m_db[i]));
			if (i == 0) path.moveTo(pt); else path.lineTo(pt);
		}
		p.setPen(QPen(Theme::color(ThemeRole::Accent), 1.6));
		p.drawPath(path);

		p.setPen(QPen(grid_color, 1));
		p.setBrush(Qt::NoBrush);
		p.drawRect(area);
	}

private:

	std::vector<double> m_freqs, m_db, m_cutoffs;
	double m_nyquist = 0, m_attenuation = 80;
	QString m_message;
};


//----------------------------------------------------------------------------------------------------------------------

ProcessSoundDialog::ProcessSoundDialog(QWidget *parent, std::vector<Handle<Sound>> sounds, Operation op) :
	QDialog(parent), m_sounds(std::move(sounds))
{
	setWindowTitle(tr("Process sound"));
	setMinimumWidth(560);

	// The sections scroll if the screen is too small; the summary, the errors and the buttons remain visible.
	auto *dialog_layout = new QVBoxLayout(this);
	auto *layout = addScrollingContent(this, dialog_layout);

	auto *intro = new QLabel(tr("Tick what you want to do. The result is written to a new file, which is added to "
	                            "the project next to its source; the source is not modified."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	buildSoundSection(this, layout);
	buildChannelSection(layout);
	buildRestorationSection(layout);
	buildFilterSection(layout);
	buildRateSection(layout);
	buildGainSection(layout);
	buildOutputSection(layout);

	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("summary"));
	m_summary->setWordWrap(true);
	dialog_layout->addWidget(m_summary);

	m_error = new QLabel(this);
	m_error->setObjectName(QStringLiteral("error"));
	m_error->setWordWrap(true);
	QPalette pal = m_error->palette();
	pal.setColor(QPalette::WindowText, Theme::color(ThemeRole::Error));
	m_error->setPalette(pal);
	dialog_layout->addWidget(m_error);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	m_ok_button = buttons->button(QDialogButtonBox::Ok);
	m_ok_button->setText(tr("Process"));
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		rememberSettings();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	dialog_layout->addWidget(buttons);

	m_response_timer = new QTimer(this);
	m_response_timer->setSingleShot(true);
	m_response_timer->setInterval(150);
	connect(m_response_timer, &QTimer::timeout, this, &ProcessSoundDialog::updateResponse);

	// The section of the command that opened the dialog is ticked.
	m_channel_group->setChecked(op == Operation::Mono && m_channel_group->isEnabled());
	m_offset_check->setChecked(op == Operation::Restore);
	m_hum_check->setChecked(op == Operation::Restore);
	m_filter_group->setChecked(op == Operation::Filter);
	m_plot->setVisible(op == Operation::Filter);
	m_filter_info->setVisible(op == Operation::Filter);
	m_rate_group->setChecked(op == Operation::Resample);
	m_gain_group->setChecked(op == Operation::Amplitude);

	onSoundsChanged();
	onFilterTypeChanged();
	onGainModeChanged();
	layout->addStretch();
	fitDialogToContent(this, 560);

	switch (op)
	{
		case Operation::Restore:  m_offset_check->setFocus(); break;
		case Operation::Filter:   m_f1_spin->setFocus(); break;
		case Operation::Resample: m_rate_combo->setFocus(); break;
		case Operation::Amplitude: m_gain_spin->setFocus(); break;
		default: break;
	}
}

void ProcessSoundDialog::buildSoundSection(QWidget *parent, QVBoxLayout *layout)
{
	auto *form = new QFormLayout;
	if (m_sounds.empty())
	{
		m_sound_combo = new QComboBox(parent);
		for (auto &sound : Project::get()->get_sounds())
		{
			if (!sound->has_path()) continue;
			m_sound_combo->addItem(soundName(*sound), qstr(sound->path()));
		}
		form->addRow(tr("Sound:"), m_sound_combo);
		connect(m_sound_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
			onSoundsChanged();
		});
	}
	m_sound_label = new QLabel(parent);
	m_sound_label->setWordWrap(true);
	form->addRow(m_sounds.empty() ? QString() : m_sounds.size() > 1 ? tr("Sounds:") : tr("Sound:"), m_sound_label);
	layout->addLayout(form);
}

void ProcessSoundDialog::buildChannelSection(QVBoxLayout *layout)
{
	m_channel_group = new QGroupBox(tr("Channels"), this);
	m_channel_group->setCheckable(true);
	m_channel_group->setObjectName(QStringLiteral("channels"));
	auto *box = new QVBoxLayout(m_channel_group);

	m_average_radio = new QRadioButton(tr("Convert to mono: average of all the channels"), m_channel_group);
	box->addWidget(m_average_radio);

	auto *row = new QHBoxLayout;
	m_select_radio = new QRadioButton(tr("Keep only channel"), m_channel_group);
	m_channel_spin = new QSpinBox(m_channel_group);
	m_channel_spin->setRange(1, 2);
	row->addWidget(m_select_radio);
	row->addWidget(m_channel_spin);
	row->addStretch();
	box->addLayout(row);

	auto *group = new QButtonGroup(m_channel_group);
	group->addButton(m_average_radio);
	group->addButton(m_select_radio);
	(last_settings.average ? m_average_radio : m_select_radio)->setChecked(true);

	connect(m_channel_group, &QGroupBox::toggled, this, [this](bool) { refresh(); });
	connect(m_average_radio, &QRadioButton::toggled, this, [this](bool) { refresh(); });
	connect(m_channel_spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
		m_select_radio->setChecked(true);
		refresh();
	});

	layout->addWidget(m_channel_group);
}

void ProcessSoundDialog::buildRestorationSection(QVBoxLayout *layout)
{
	auto *group = new QGroupBox(tr("Restoration"), this);
	auto *box = new QVBoxLayout(group);

	m_offset_check = new QCheckBox(tr("Remove the DC offset"), group);
	m_offset_check->setObjectName(QStringLiteral("dcOffset"));
	m_offset_check->setToolTip(tr("Center the signal on zero, by subtracting its mean from each channel"));
	box->addWidget(m_offset_check);

	auto *row = new QHBoxLayout;
	m_hum_check = new QCheckBox(tr("Remove the hum at"), group);
	m_hum_check->setObjectName(QStringLiteral("hum"));
	m_hum_check->setToolTip(tr("Remove the frequency of the electric network and its harmonics"));
	m_hum_combo = new QComboBox(group);
	m_hum_combo->setObjectName(QStringLiteral("humFrequency"));
	m_hum_combo->addItem(tr("50 Hz"), 50.0);
	m_hum_combo->addItem(tr("60 Hz"), 60.0);
	m_hum_combo->setToolTip(tr("60 Hz in most of the Americas and in South Korea, Taiwan, the Philippines and Saudi Arabia; "
	                           "50 or 60 Hz in Japan, depending on the region; 50 Hz in most other countries"));
	m_hum_combo->setCurrentIndex(std::max(0, m_hum_combo->findData(last_settings.hum_frequency)));
	m_hum_max_spin = new QDoubleSpinBox(group);
	m_hum_max_spin->setObjectName(QStringLiteral("humMax"));
	m_hum_max_spin->setRange(60, 20000);
	m_hum_max_spin->setDecimals(0);
	m_hum_max_spin->setSingleStep(100);
	m_hum_max_spin->setSuffix(tr(" Hz"));
	m_hum_max_spin->setKeyboardTracking(false);
	m_hum_max_spin->setValue(last_settings.hum_max);
	m_hum_max_spin->setToolTip(tr("The harmonics above this frequency are not removed"));
	row->addWidget(m_hum_check);
	row->addWidget(m_hum_combo);
	row->addWidget(new QLabel(tr("and its harmonics up to"), group));
	row->addWidget(m_hum_max_spin);
	row->addStretch();
	box->addLayout(row);

	m_hum_info = new QLabel(tr("The filter also removes the parts of the voice that are within a few hertz of a harmonic. "
	                           "Use the original sound for acoustic measurements."), group);
	m_hum_info->setObjectName(QStringLiteral("humInfo"));
	m_hum_info->setWordWrap(true);
	m_hum_info->setForegroundRole(QPalette::PlaceholderText);
	m_hum_info->setVisible(false);
	box->addWidget(m_hum_info);

	connect(m_offset_check, &QCheckBox::toggled, this, [this](bool) { refresh(); });
	connect(m_hum_check, &QCheckBox::toggled, this, [this](bool checked) {
		m_hum_info->setVisible(checked);
		refresh();
		if (isVisible()) fitDialogToContent(this, 560);
	});
	connect(m_hum_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });
	connect(m_hum_max_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { refresh(); });

	layout->addWidget(group);
}

void ProcessSoundDialog::buildFilterSection(QVBoxLayout *layout)
{
	m_filter_group = new QGroupBox(tr("Filter"), this);
	m_filter_group->setCheckable(true);
	m_filter_group->setObjectName(QStringLiteral("filter"));
	auto *box = new QVBoxLayout(m_filter_group);
	auto *form = new QFormLayout;

	m_filter_type = new QComboBox(m_filter_group);
	m_filter_type->setObjectName(QStringLiteral("filterType"));
	m_filter_type->addItem(tr("Low-pass: keep frequencies below the cutoff"), int(speech::FilterType::LowPass));
	m_filter_type->addItem(tr("High-pass: keep frequencies above the cutoff"), int(speech::FilterType::HighPass));
	m_filter_type->addItem(tr("Band-pass: keep frequencies inside a band"), int(speech::FilterType::BandPass));
	m_filter_type->addItem(tr("Band-stop: remove frequencies inside a band"), int(speech::FilterType::BandStop));
	m_filter_type->setCurrentIndex(std::max(0, m_filter_type->findData(last_settings.filter_type)));
	form->addRow(tr("Type:"), m_filter_type);

	auto makeHz = [this]() {
		auto *spin = new QDoubleSpinBox(m_filter_group);
		spin->setRange(0.1, 384000);
		spin->setDecimals(1);
		spin->setSuffix(tr(" Hz"));
		spin->setKeyboardTracking(false);
		return spin;
	};
	m_f1_spin = makeHz();
	m_f1_spin->setObjectName(QStringLiteral("f1"));
	m_f1_spin->setValue(last_settings.f1);
	m_f1_label = new QLabel(m_filter_group);
	form->addRow(m_f1_label, m_f1_spin);
	m_f2_spin = makeHz();
	m_f2_spin->setObjectName(QStringLiteral("f2"));
	m_f2_spin->setValue(last_settings.f2);
	m_f2_label = new QLabel(tr("Upper frequency:"), m_filter_group);
	form->addRow(m_f2_label, m_f2_spin);

	auto *tw_row = new QHBoxLayout;
	m_auto_transition = new QCheckBox(tr("Automatic"), m_filter_group);
	m_auto_transition->setChecked(last_settings.auto_transition);
	m_transition_spin = makeHz();
	m_transition_spin->setValue(last_settings.transition);
	m_transition_spin->setEnabled(!last_settings.auto_transition);
	tw_row->addWidget(m_transition_spin);
	tw_row->addWidget(m_auto_transition);
	tw_row->addStretch();
	auto *tw_label = new QLabel(tr("Transition width:"), m_filter_group);
	tw_label->setToolTip(tr("Width of the band over which the gain goes from the passband to the stopband. The cutoff "
	                        "frequency lies in its middle, where the gain is -6 dB. Narrower bands make sharper but "
	                        "longer filters. Automatic: 100 Hz, or less if that does not fit."));
	m_transition_spin->setToolTip(tw_label->toolTip());
	form->addRow(tw_label, tw_row);

	m_attenuation_spin = new QDoubleSpinBox(m_filter_group);
	m_attenuation_spin->setRange(20, 150);
	m_attenuation_spin->setDecimals(0);
	m_attenuation_spin->setSuffix(tr(" dB"));
	m_attenuation_spin->setKeyboardTracking(false);
	m_attenuation_spin->setValue(last_settings.attenuation);
	m_attenuation_spin->setToolTip(tr("Minimum attenuation of the frequencies that are removed"));
	form->addRow(tr("Stopband attenuation:"), m_attenuation_spin);

	box->addLayout(form);

	m_plot = new FilterResponsePlot(m_filter_group);
	box->addWidget(m_plot);

	m_filter_info = new QLabel(m_filter_group);
	m_filter_info->setObjectName(QStringLiteral("filterInfo"));
	m_filter_info->setWordWrap(true);
	m_filter_info->setForegroundRole(QPalette::PlaceholderText);
	box->addWidget(m_filter_info);

	connect(m_filter_group, &QGroupBox::toggled, this, [this](bool checked) {
		// The response plot is only worth its room when the filter is on.
		m_plot->setVisible(checked);
		m_filter_info->setVisible(checked);
		refresh();
		if (isVisible()) fitDialogToContent(this, 560);
	});
	connect(m_filter_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
		onFilterTypeChanged();
	});
	for (auto *spin : { m_f1_spin, m_f2_spin, m_transition_spin, m_attenuation_spin })
		connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { refresh(); });
	connect(m_auto_transition, &QCheckBox::toggled, this, [this](bool checked) {
		m_transition_spin->setEnabled(!checked);
		refresh();
	});

	layout->addWidget(m_filter_group);
}

void ProcessSoundDialog::buildRateSection(QVBoxLayout *layout)
{
	m_rate_group = new QGroupBox(tr("Sample rate"), this);
	m_rate_group->setCheckable(true);
	m_rate_group->setObjectName(QStringLiteral("rate"));
	auto *row = new QHBoxLayout(m_rate_group);
	row->addWidget(new QLabel(tr("New sample rate:"), m_rate_group));
	m_rate_combo = new QComboBox(m_rate_group);
	m_rate_combo->setObjectName(QStringLiteral("rateCombo"));
	m_rate_combo->setEditable(true);
	m_rate_combo->setInsertPolicy(QComboBox::NoInsert);
	m_rate_combo->setValidator(new QIntValidator(1000, 768000, m_rate_combo));
	for (int rate : COMMON_RATES)
		m_rate_combo->addItem(QString::number(rate));
	m_rate_combo->setCurrentText(QString::number(last_settings.rate));
	row->addWidget(m_rate_combo);
	row->addWidget(new QLabel(tr("Hz"), m_rate_group));
	row->addStretch();

	connect(m_rate_group, &QGroupBox::toggled, this, [this](bool) { refresh(); });
	connect(m_rate_combo, &QComboBox::currentTextChanged, this, [this](const QString &) { refresh(); });

	layout->addWidget(m_rate_group);
}

void ProcessSoundDialog::buildGainSection(QVBoxLayout *layout)
{
	m_gain_group = new QGroupBox(tr("Amplitude"), this);
	m_gain_group->setCheckable(true);
	m_gain_group->setObjectName(QStringLiteral("gain"));
	auto *box = new QVBoxLayout(m_gain_group);
	auto *row = new QHBoxLayout;

	m_gain_mode = new QComboBox(m_gain_group);
	m_gain_mode->setObjectName(QStringLiteral("gainMode"));
	m_gain_mode->addItem(tr("Change the level by"), int(GainSpec::Mode::Decibels));
	m_gain_mode->addItem(tr("Scale the peak to"), int(GainSpec::Mode::Peak));
	m_gain_mode->addItem(tr("Scale the intensity to"), int(GainSpec::Mode::Intensity));
	m_gain_mode->setCurrentIndex(std::max(0, m_gain_mode->findData(last_settings.gain_mode)));
	row->addWidget(m_gain_mode);

	m_gain_spin = new QDoubleSpinBox(m_gain_group);
	m_gain_spin->setObjectName(QStringLiteral("gainValue"));
	m_gain_spin->setDecimals(1);
	m_gain_spin->setSingleStep(1);
	m_gain_spin->setKeyboardTracking(false);
	row->addWidget(m_gain_spin);
	row->addStretch();
	box->addLayout(row);

	m_gain_info = new QLabel(m_gain_group);
	m_gain_info->setObjectName(QStringLiteral("gainInfo"));
	m_gain_info->setWordWrap(true);
	m_gain_info->setForegroundRole(QPalette::PlaceholderText);
	box->addWidget(m_gain_info);

	connect(m_gain_group, &QGroupBox::toggled, this, [this](bool) { refresh(); });
	connect(m_gain_mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
		onGainModeChanged();
	});
	connect(m_gain_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
		// Each mode remembers its own value.
		switch (GainSpec::Mode(m_gain_mode->currentData().toInt()))
		{
			case GainSpec::Mode::Decibels:  last_settings.gain_db = value; break;
			case GainSpec::Mode::Peak:      last_settings.peak_db = value; break;
			case GainSpec::Mode::Intensity: last_settings.intensity = value; break;
			default: break;
		}
		refresh();
	});

	layout->addWidget(m_gain_group);
}

void ProcessSoundDialog::onGainModeChanged()
{
	QSignalBlocker block(m_gain_spin);
	switch (GainSpec::Mode(m_gain_mode->currentData().toInt()))
	{
		case GainSpec::Mode::Peak:
			m_gain_spin->setRange(-60, 0);
			m_gain_spin->setSuffix(tr(" dB FS"));
			m_gain_spin->setValue(last_settings.peak_db);
			m_gain_info->setText(tr("The highest sample of the result reaches this level (0 dB FS is full scale; "
			                        "-1 dB leaves a little headroom)."));
			break;
		case GainSpec::Mode::Intensity:
			m_gain_spin->setRange(0, 120);
			m_gain_spin->setSuffix(tr(" dB"));
			m_gain_spin->setValue(last_settings.intensity);
			m_gain_info->setText(tr("Average intensity, as Praat measures it (the samples taken as pascals, relative "
			                        "to 2·10⁻⁵ Pa). Use it to give several sounds the same loudness; high targets may "
			                        "clip."));
			break;
		default:
			m_gain_spin->setRange(-60, 60);
			m_gain_spin->setSuffix(tr(" dB"));
			m_gain_spin->setValue(last_settings.gain_db);
			m_gain_info->setText(tr("+6 dB doubles the amplitude, -6 dB halves it."));
			break;
	}
	refresh();
}

GainSpec ProcessSoundDialog::gainSpec() const
{
	GainSpec gain;
	gain.mode = GainSpec::Mode(m_gain_mode->currentData().toInt());
	gain.value = m_gain_spin->value();
	if (gain.mode == GainSpec::Mode::Peak)
		gain.value = std::pow(10.0, gain.value / 20);
	return gain;
}

void ProcessSoundDialog::buildOutputSection(QVBoxLayout *layout)
{
	auto *group = new QGroupBox(tr("Output"), this);
	auto *form = new QFormLayout(group);

	auto *path_row = new QHBoxLayout;
	m_path_edit = new QLineEdit(group);
	m_path_edit->setObjectName(QStringLiteral("path"));
	m_browse_button = new QPushButton(tr("Browse..."), group);
	path_row->addWidget(m_path_edit);
	path_row->addWidget(m_browse_button);
	m_path_label = new QLabel(tr("File:"), group);
	form->addRow(m_path_label, path_row);

	m_format_combo = new QComboBox(group);
	struct Entry { Sound::Format fmt; const char *label; };
	const Entry entries[] = {
		{ Sound::Format::WAV,  "WAV" },
		{ Sound::Format::AIFF, "AIFF" },
		{ Sound::Format::FLAC, "FLAC" },
		{ Sound::Format::OGG,  "Ogg Vorbis" },
#ifdef SF_FORMAT_MPEG
		{ Sound::Format::MP3,  "MP3" },
#endif
	};
	for (auto &e : entries)
	{
		bool ok = runtimeSupports(e.fmt);
		m_format_combo->addItem(ok ? tr(e.label) : tr("%1 (not available in this build)").arg(tr(e.label)), int(e.fmt));
		if (auto *model = qobject_cast<QStandardItemModel *>(m_format_combo->model()))
		{
			auto *item = model->item(m_format_combo->count() - 1);
			item->setFlags(ok ? (item->flags() | Qt::ItemIsEnabled) : (item->flags() & ~Qt::ItemIsEnabled));
		}
	}
	int fmt_index = m_format_combo->findData(last_settings.format);
	m_format_combo->setCurrentIndex(fmt_index < 0 ? 0 : fmt_index);
	form->addRow(tr("Format:"), m_format_combo);

	m_names_label = new QLabel(group);
	m_names_label->setWordWrap(true);
	m_names_label->setForegroundRole(QPalette::PlaceholderText);
	form->addRow(QString(), m_names_label);

	connect(m_browse_button, &QPushButton::clicked, this, &ProcessSoundDialog::onBrowse);
	connect(m_path_edit, &QLineEdit::textChanged, this, [this](const QString &) {
		m_error->clear();
		refresh();
	});
	connect(m_format_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });

	layout->addWidget(group);
}

std::vector<Handle<Sound>> ProcessSoundDialog::sounds() const
{
	if (m_sound_combo)
	{
		auto path = ustr(m_sound_combo->currentData().toString());
		for (auto &sound : Project::get()->get_sounds())
		{
			if (sound->path() == path)
				return { sound };
		}
		return {};
	}
	return m_sounds;
}

Sound *ProcessSoundDialog::firstSound() const
{
	auto list = sounds();
	return list.empty() ? nullptr : list.front().get();
}

int ProcessSoundDialog::targetRate(const Sound &sound) const
{
	if (m_rate_group->isChecked())
	{
		bool ok = false;
		int rate = m_rate_combo->currentText().toInt(&ok);
		if (ok && rate > 0) return rate;
	}
	return sound.sample_rate();
}

speech::FilterSpec ProcessSoundDialog::filterSpec() const
{
	speech::FilterSpec spec;
	spec.type = speech::FilterType(m_filter_type->currentData().toInt());
	spec.f1 = m_f1_spin->value();
	spec.f2 = m_f2_spin->value();
	spec.transition = m_auto_transition->isChecked() ? 0 : m_transition_spin->value();
	spec.attenuation = m_attenuation_spin->value();
	return spec;
}

SoundProcessing ProcessSoundDialog::processing() const
{
	SoundProcessing p;
	if (m_channel_group->isEnabled() && m_channel_group->isChecked())
	{
		p.channels = m_average_radio->isChecked() ? SoundProcessing::Channels::Average : SoundProcessing::Channels::Select;
		p.channel = m_channel_spin->value();
	}
	p.remove_dc_offset = m_offset_check->isChecked();
	if (m_hum_check->isChecked())
		p.hum = speech::HumSpec { m_hum_combo->currentData().toDouble(), m_hum_max_spin->value() };
	if (m_filter_group->isChecked())
		p.filters.push_back(filterSpec());
	if (m_rate_group->isChecked())
	{
		bool ok = false;
		int rate = m_rate_combo->currentText().toInt(&ok);
		p.sample_rate = ok ? rate : 0;
	}
	if (m_gain_group->isChecked())
		p.gain = gainSpec();
	return p;
}

Sound::Format ProcessSoundDialog::outputFormat() const
{
	return Sound::Format(m_format_combo->currentData().toInt());
}

String ProcessSoundDialog::suggestedName(const Sound &sound) const
{
	auto stem = filesystem::strip_ext(filesystem::base_name(sound.path()));
	auto suffix = processing_suffix(processing(), sound.sample_rate());
	String name = stem;
	name.append("_");
	name.append(suffix.empty() ? String("converted") : suffix);
	name.append(Sound::extension_for(outputFormat()));
	return name;
}

String ProcessSoundDialog::outputPath(const Sound &sound) const
{
	if (isBatch())
		return unique_path(filesystem::join(ustr(m_path_edit->text()), suggestedName(sound)));
	return ustr(m_path_edit->text());
}

void ProcessSoundDialog::onSoundsChanged()
{
	auto list = sounds();
	int max_channels = 1;
	for (auto &s : list) max_channels = std::max(max_channels, s->nchannel());

	if (list.size() == 1)
	{
		auto &s = *list.front();
		auto info = tr("%1, %2, %3 s").arg(rateText(s.sample_rate()), channelText(s.nchannel()))
		                              .arg(s.duration(), 0, 'f', 2);
		m_sound_label->setText(m_sound_combo ? info : QStringLiteral("<b>%1</b> (%2)").arg(soundName(s).toHtmlEscaped(), info));
	}
	else if (list.empty())
	{
		m_sound_label->setText(tr("There are no sounds in the project."));
	}
	else
	{
		QStringList names;
		for (size_t i = 0; i < std::min<size_t>(list.size(), 4); i++) names << soundName(*list[i]);
		if (list.size() > 4) names << QStringLiteral("…");
		m_sound_label->setText(tr("%1 (%2 files)").arg(names.join(QStringLiteral(", "))).arg(list.size()));
	}

	// Mixing to mono needs more than one channel.
	bool multichannel = max_channels > 1;
	m_channel_group->setEnabled(multichannel);
	m_channel_group->setTitle(multichannel ? tr("Channels") : tr("Channels (already mono)"));
	if (!multichannel) m_channel_group->setChecked(false);
	m_channel_spin->setMaximum(max_channels);

	m_path_label->setText(isBatch() ? tr("Folder:") : tr("File:"));
	m_names_label->setVisible(isBatch());
	m_suggested.clear();
	m_path_edit->clear();
	refresh();
}

void ProcessSoundDialog::onFilterTypeChanged()
{
	auto type = speech::FilterType(m_filter_type->currentData().toInt());
	bool band = (type == speech::FilterType::BandPass || type == speech::FilterType::BandStop);
	m_f1_label->setText(band ? tr("Lower frequency:") : tr("Cutoff frequency:"));
	m_f2_label->setVisible(band);
	m_f2_spin->setVisible(band);
	refresh();
	if (isVisible()) fitDialogToContent(this, 560);
}

void ProcessSoundDialog::onBrowse()
{
	auto *sound = firstSound();
	if (!sound) return;

	if (isBatch())
	{
		auto dir = getExistingDirectory(this, tr("Folder for the processed sounds"));
		if (!dir.isEmpty()) m_path_edit->setText(dir);
		return;
	}

	auto fmt = outputFormat();
	auto chosen = getSaveFileName(this, tr("Save processed sound"), fileFilter(fmt), qstr(suggestedName(*sound)),
	                              qstr(filesystem::directory_name(sound->path())));
	if (!chosen.isEmpty()) m_path_edit->setText(chosen);
}

void ProcessSoundDialog::refresh()
{
	if (!m_ok_button) return;   // still being built

	auto list = sounds();
	auto *first = list.empty() ? nullptr : list.front().get();
	auto p = processing();

	// Suggested output: replaced as long as the user has not typed their own.
	if (first)
	{
		QString suggestion;
		if (isBatch())
			suggestion = qstr(filesystem::directory_name(first->path()));
		else
			suggestion = qstr(unique_path(filesystem::join(filesystem::directory_name(first->path()), suggestedName(*first))));

		if (m_path_edit->text().isEmpty() || m_path_edit->text() == m_suggested)
		{
			m_suggested = suggestion;
			QSignalBlocker block(m_path_edit);
			m_path_edit->setText(suggestion);
		}
		if (isBatch())
			m_names_label->setText(tr("Files are named after their source, e.g. %1").arg(qstr(suggestedName(*first))));
	}

	// Validation.
	QString error;
	if (!first)
	{
		error = tr("Choose a sound.");
	}
	else if (m_path_edit->text().trimmed().isEmpty())
	{
		error = isBatch() ? tr("Choose a folder.") : tr("Choose an output file.");
	}
	else if (m_rate_group->isChecked() && p.sample_rate <= 0)
	{
		error = tr("Enter a sample rate.");
	}
	else if (!isBatch() && ustr(m_path_edit->text()) == first->path())
	{
		error = tr("The output file cannot be the source file.");
	}
	else
	{
		for (auto &s : list)
		{
			if (p.channels == SoundProcessing::Channels::Select && p.channel > s->nchannel())
			{
				error = tr("%1 has no channel %2.").arg(soundName(*s)).arg(p.channel);
				break;
			}
			try
			{
				int filter_rate = std::min(s->sample_rate(), targetRate(*s));
				if (p.hum) speech::validate_hum_filter(*p.hum, filter_rate);
				for (auto &spec : p.filters) speech::validate_filter(spec, filter_rate);
			}
			catch (std::exception &e)
			{
				error = QString::fromUtf8(e.what()).remove(QStringLiteral("[Argument error] "));
				if (targetRate(*s) < s->sample_rate())
					error += tr(". The filter is applied after resampling to %1.").arg(rateText(targetRate(*s)));
				if (list.size() > 1) error = soundName(*s) + QStringLiteral(": ") + error;
				break;
			}
		}
	}
	m_error->setText(error);
	m_error->setVisible(!error.isEmpty());
	m_ok_button->setEnabled(error.isEmpty());

	// Summary: what happens to the (first) sound.
	if (first)
	{
		int nc = (p.channels == SoundProcessing::Channels::Keep) ? first->nchannel() : 1;
		QStringList steps;
		if (p.channels == SoundProcessing::Channels::Average) steps << tr("average the channels");
		if (p.channels == SoundProcessing::Channels::Select) steps << tr("keep channel %1").arg(p.channel);
		if (p.remove_dc_offset) steps << tr("remove the DC offset");
		if (p.hum) steps << tr("remove the hum at %1 Hz").arg(p.hum->frequency);
		for (auto &spec : p.filters) steps << QString::fromStdString(speech::describe_filter(spec));
		int rate = targetRate(*first);
		if (rate != first->sample_rate()) steps << tr("resample");
		switch (p.gain.mode)
		{
			case GainSpec::Mode::Decibels:
				steps << tr("change the level by %1 dB").arg(QString::asprintf("%+g", p.gain.value));
				break;
			case GainSpec::Mode::Peak:
				steps << tr("scale the peak to %1 dB FS").arg(m_gain_spin->value(), 0, 'g', 4);
				break;
			case GainSpec::Mode::Intensity:
				steps << tr("scale the intensity to %1 dB").arg(p.gain.value, 0, 'g', 4);
				break;
			default:
				break;
		}
		QString what = steps.isEmpty() ? tr("format conversion only") : steps.join(QStringLiteral(", "));
		auto summary = tr("%1 %2 → %3 %4 (%5)").arg(rateText(first->sample_rate()), channelText(first->nchannel()),
		                                           rateText(rate), channelText(nc), what);
		if (isBatch()) summary = soundName(*first) + QStringLiteral(": ") + summary;
		m_summary->setText(summary);
	}
	else
	{
		m_summary->clear();
	}

	scheduleResponse();
}

void ProcessSoundDialog::scheduleResponse()
{
	if (m_response_timer && m_filter_group->isChecked())
		m_response_timer->start();
}

void ProcessSoundDialog::updateResponse()
{
	auto *sound = firstSound();
	if (!sound || !m_filter_group->isChecked())
		return;

	auto spec = filterSpec();
	const double rate = std::min(sound->sample_rate(), targetRate(*sound));
	try
	{
		auto kernel = speech::design_filter(spec, rate);
		const double nyquist = rate / 2;
		const int npoint = 240;
		std::vector<double> freqs(npoint);
		for (int i = 0; i < npoint; i++)
			freqs[size_t(i)] = FilterResponsePlot::FMIN * std::pow(nyquist / FilterResponsePlot::FMIN, double(i) / (npoint - 1));
		auto db = speech::frequency_response_db(kernel, rate, freqs);
		std::vector<double> cutoffs { spec.f1 };
		if (spec.type == speech::FilterType::BandPass || spec.type == speech::FilterType::BandStop)
			cutoffs.push_back(spec.f2);
		m_plot->setResponse(std::move(freqs), std::move(db), nyquist, spec.attenuation, std::move(cutoffs));

		double tw = spec.transition > 0 ? spec.transition : speech::default_transition_width(spec, rate);
		m_filter_info->setText(tr("Linear phase, no delay. Transition width %1 Hz; %2 taps (%3 ms) at %4.")
			.arg(tw, 0, 'g', 4).arg(kernel.size()).arg(1000.0 * double(kernel.size()) / rate, 0, 'f', 1)
			.arg(rateText(int(rate))));
	}
	catch (std::exception &e)
	{
		m_plot->setMessage(QString::fromUtf8(e.what()).remove(QStringLiteral("[Argument error] ")));
		m_filter_info->clear();
	}
}

void ProcessSoundDialog::rememberSettings() const
{
	last_settings.valid = true;
	last_settings.average = m_average_radio->isChecked();
	last_settings.hum_frequency = m_hum_combo->currentData().toDouble();
	last_settings.hum_max = m_hum_max_spin->value();
	last_settings.filter_type = m_filter_type->currentData().toInt();
	last_settings.f1 = m_f1_spin->value();
	last_settings.f2 = m_f2_spin->value();
	last_settings.auto_transition = m_auto_transition->isChecked();
	last_settings.transition = m_transition_spin->value();
	last_settings.attenuation = m_attenuation_spin->value();
	bool ok = false;
	int rate = m_rate_combo->currentText().toInt(&ok);
	if (ok) last_settings.rate = rate;
	last_settings.format = m_format_combo->currentData().toInt();
	last_settings.gain_mode = m_gain_mode->currentData().toInt();
}


//----------------------------------------------------------------------------------------------------------------------

void fillProcessMenu(QMenu *menu, QWidget *parent, std::function<std::vector<Handle<Sound>>()> sounds,
                     const QString &mono_reason, bool main_menu)
{
	using Op = ProcessSoundDialog::Operation;
	menu->setToolTipsVisible(true);
	auto add = [&](const char *id, const QString &tip, Op op) {
		auto *action = main_menu ? CommandRegistry::add(menu, id)
		                         : menu->addAction(CommandRegistry::find(QString::fromLatin1(id))->label);
		action->setToolTip(tip);
		action->setStatusTip(tip);
		QObject::connect(action, &QAction::triggered, parent, [parent, sounds, op]() {
			processSounds(parent, sounds(), op);
		});
		return action;
	};
	add("sound.resample", QObject::tr("Write a copy of the sound at another sample rate"), Op::Resample);
	auto *mono = add("sound.convert_to_mono",
	                 QObject::tr("Write a copy of the sound with the channels averaged, or only one of them"), Op::Mono);
	add("sound.remove_dc_offset_and_hum",
	    QObject::tr("Write a copy of the sound centered on zero, without the hum of the electric network"), Op::Restore);
	add("sound.filter",
	    QObject::tr("Write a filtered copy of the sound: low-pass, high-pass, band-pass or band-stop"), Op::Filter);
	add("sound.change_amplitude",
	    QObject::tr("Write a copy of the sound louder or softer: by a number of decibels, or scaled to a peak or an "
	                "intensity"), Op::Amplitude);
	menu->addSeparator();
	add("sound.convert_format", QObject::tr("Write a copy of the sound in another file format"), Op::Convert);

	if (!mono_reason.isEmpty())
	{
		mono->setEnabled(false);
		mono->setToolTip(mono_reason);
	}
}


bool runInBackground(QWidget *parent, const QString &title, size_t count, std::function<QString(size_t)> label,
                     std::function<void(size_t, const std::function<bool(double)> &)> work)
{
	if (count == 0)
		return true;

	// The work runs on a thread of its own; this thread shows the progress and lets the user cancel. The progress
	// dialog is application-modal, so the project cannot change in the meantime.
	std::atomic<double> fraction { 0 };
	std::atomic<size_t> current { 0 };
	std::atomic<bool> cancel { false }, done { false };
	bool cancelled = false;

	std::thread worker([&]() {
		for (size_t i = 0; i < count && !cancel; i++)
		{
			current = i;
			auto progress = [&, i](double f) {
				fraction = (double(i) + f) / double(count);
				return !cancel.load();
			};
			try
			{
				work(i, progress);
			}
			catch (ProcessingCancelled &)
			{
				break;
			}
			catch (...)
			{
				// `work` reports its own errors: nothing may escape the thread.
			}
		}
		done = true;
	});

	QProgressDialog progress(QObject::tr("Processing..."), QObject::tr("Cancel"), 0, 1000, parent);
	progress.setWindowTitle(title);
	progress.setWindowModality(Qt::ApplicationModal);
	progress.setMinimumWidth(420);
	progress.setAutoClose(false);
	progress.setAutoReset(false);
	QObject::connect(&progress, &QProgressDialog::canceled, [&]() {
		cancel = true;
		cancelled = true;
	});

	QEventLoop loop;
	QTimer timer;
	timer.setInterval(50);
	QObject::connect(&timer, &QTimer::timeout, [&]() {
		if (done)
		{
			loop.quit();
			return;
		}
		// A modal progress dialog processes events in setValue(), user input included: leave it alone until shown.
		if (!progress.isVisible())
			return;
		size_t i = current;
		progress.setLabelText(count == 1
			? QObject::tr("Processing %1...").arg(label(0))
			: QObject::tr("Processing %1 (%2 of %3)...").arg(label(i)).arg(i + 1).arg(count));
		progress.setValue(int(fraction * 1000));
	});
	timer.start();

	// Short jobs finish before the progress dialog would be worth showing: wait a moment without letting the user
	// act, then show it.
	QApplication::setOverrideCursor(Qt::WaitCursor);
	QTimer::singleShot(400, &loop, &QEventLoop::quit);
	loop.exec(QEventLoop::ExcludeUserInputEvents);
	QApplication::restoreOverrideCursor();
	if (!done)
	{
		progress.show();
		loop.exec();
	}
	timer.stop();
	worker.join();
	progress.close();

	return !cancelled;
}


int processSounds(QWidget *parent, std::vector<Handle<Sound>> sounds, ProcessSoundDialog::Operation op)
{
	auto *project = Project::get();
	if (sounds.empty() && project->get_sounds().empty())
	{
		QMessageBox::warning(parent, QObject::tr("Process sound"),
		                     QObject::tr("There are no sound files in the project. Please add a sound file first."));
		return 0;
	}

	ProcessSoundDialog dlg(parent, std::move(sounds), op);
	if (dlg.exec() != QDialog::Accepted)
		return 0;

	struct Job
	{
		Handle<Sound> source;
		String out_path;
		Handle<Sound> result;
		SoundProcessingReport report;
		QString error;
	};
	std::vector<Job> jobs;
	for (auto &s : dlg.sounds())
		jobs.push_back({ s, dlg.outputPath(*s), {}, {}, {} });
	if (jobs.empty())
		return 0;

	const auto processing = dlg.processing();
	const auto format = dlg.outputFormat();

	bool cancelled = !runInBackground(parent, QObject::tr("Process sound"), jobs.size(),
		[&](size_t i) { return soundName(*jobs[i].source); },
		[&](size_t i, const std::function<bool(double)> &progress) {
			auto p = processing;
			p.progress = progress;
			try
			{
				jobs[i].result = process_sound(*jobs[i].source, jobs[i].out_path, format, p, &jobs[i].report);
			}
			catch (ProcessingCancelled &)
			{
				throw;
			}
			catch (std::exception &e)
			{
				jobs[i].error = QString::fromUtf8(e.what());
			}
		});

	// Add the new files to the project, each after its source or in the folder that matches its own.
	int count = 0;
	Handle<Document> added;
	QStringList errors, clipped;
	for (auto &job : jobs)
	{
		if (!job.error.isEmpty())
		{
			errors << QStringLiteral("%1: %2").arg(soundName(*job.source), job.error);
			continue;
		}
		if (!job.result)
			continue;

		if (auto doc = project->add_derived_file(job.out_path, *job.source))
			added = std::move(doc);
		count++;

		if (job.report.clipped_samples > 0)
		{
			clipped << QObject::tr("%1: %2 samples clipped (peak %3 dB above full scale)")
				.arg(soundName(*job.result)).arg(job.report.clipped_samples)
				.arg(20 * std::log10(job.report.peak), 0, 'f', 1);
		}
	}
	if (count > 0)
	{
		project->modify();
		project->notify_update();
	}

	if (!errors.isEmpty())
	{
		QMessageBox::warning(parent, QObject::tr("Process sound"),
			QObject::tr("Some sounds could not be processed:\n\n%1").arg(errors.join(QStringLiteral("\n"))));
	}
	if (!clipped.isEmpty())
	{
		QMessageBox::warning(parent, QObject::tr("Process sound"),
			QObject::tr("The processed signal went beyond full scale and was clipped:\n\n%1\n\nFiltering or raising "
			            "the level can make peaks higher than in the source. Choose a lower level (Change amplitude) "
			            "if the clipping is audible.").arg(clipped.join(QStringLiteral("\n"))));
	}
	if (cancelled && count < int(jobs.size()) && errors.isEmpty() && count > 0)
	{
		QMessageBox::information(parent, QObject::tr("Process sound"),
			QObject::tr("Canceled: %1 of %2 sounds were processed and added to the project.").arg(count).arg(jobs.size()));
	}

	// A single sound is opened; a batch would open one tab per file. A file that was already in the project is left alone.
	if (jobs.size() == 1 && added)
	{
		if (auto *window = MainWindow::instance())
			window->openDocument(added.get());
	}

	return count;
}

} // namespace phonometrica
