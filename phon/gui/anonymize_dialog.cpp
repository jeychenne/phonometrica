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
 * Created: 10/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>
#include <phon/gui/anonymize_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/process_sound_dialog.hpp>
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

QString fileName(const Document &doc)
{
	return qstr(filesystem::base_name(doc.path()));
}

QString errorText(const std::exception &e)
{
	return QString::fromUtf8(e.what()).remove(QRegularExpression(QStringLiteral("^\\[[A-Za-z/ ]+ error\\] ")));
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

// Settings of the last run, offered again next time (for this session).
struct LastSettings
{
	QString layer;
	int match = int(LabelMatch::NonEmpty);
	QString pattern;
	int method = int(AnonymizationSpec::Method::Tone);
	double frequency = 1000;
	double level = -20;
	QString formula = QStringLiteral("0.05 * sin(2*pi*500*t)");
	double cutoff = 400;
	double ramp_ms = 5;
	bool write_annotation = true;
	int masking = int(LabelMasking::Inside);
	QString replacement = QStringLiteral("xxx");
	QString suffix = QStringLiteral("_anon");
	int format = -1;   // the source's
};

LastSettings last_settings;

} // namespace


//----------------------------------------------------------------------------------------------------------------------

AnonymizeDialog::AnonymizeDialog(QWidget *parent, AnonymizeItem item, TimeSpan selection, intptr_t layer) :
	QDialog(parent)
{
	m_items.push_back(std::move(item));
	m_batch = false;
	if (selection.end > selection.start)
		m_selection = selection;
	build(m_selection, layer);
}

AnonymizeDialog::AnonymizeDialog(QWidget *parent, std::vector<AnonymizeItem> items) :
	QDialog(parent), m_items(std::move(items))
{
	m_batch = true;
	build(TimeSpan(), -1);
}

void AnonymizeDialog::build(TimeSpan selection, intptr_t layer)
{
	setWindowTitle(tr("Anonymize"));
	setMinimumWidth(560);

	auto *layout = new QVBoxLayout(this);

	auto *intro = new QLabel(tr("Hide parts of a recording, such as names or places. A copy of the sound is written, "
	                            "in which these parts are replaced, together with a copy of its annotation bound to "
	                            "it; they are added to the project next to their source, which is not modified."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	buildFileSection(layout);
	buildPartSection(layout, selection, layer);
	buildMethodSection(layout);
	buildAnnotationSection(layout);
	buildOutputSection(layout);

	m_error = new QLabel(this);
	m_error->setObjectName(QStringLiteral("error"));
	m_error->setWordWrap(true);
	QPalette pal = m_error->palette();
	pal.setColor(QPalette::WindowText, Theme::color(ThemeRole::Error));
	m_error->setPalette(pal);
	layout->addWidget(m_error);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	m_ok_button = buttons->button(QDialogButtonBox::Ok);
	m_ok_button->setText(tr("Anonymize"));
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		rememberSettings();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	// Counting the parts reads the annotations: wait until the user stops typing.
	m_count_timer = new QTimer(this);
	m_count_timer->setSingleShot(true);
	m_count_timer->setInterval(150);
	connect(m_count_timer, &QTimer::timeout, this, &AnonymizeDialog::countParts);

	onMethodChanged();
	countParts();
}

void AnonymizeDialog::buildFileSection(QVBoxLayout *layout)
{
	if (!isBatch())
	{
		auto &item = m_items.front();
		auto *form = new QFormLayout;
		auto info = tr("%1 (%2 s)").arg(fileName(*item.sound).toHtmlEscaped()).arg(item.sound->duration(), 0, 'f', 2);
		auto *label = new QLabel(QStringLiteral("<b>%1</b>").arg(info), this);
		form->addRow(tr("Sound:"), label);
		if (item.annotation)
			form->addRow(tr("Annotation:"), new QLabel(fileName(*item.annotation).toHtmlEscaped(), this));
		layout->addLayout(form);
		return;
	}

	auto *group = new QGroupBox(tr("Files"), this);
	auto *box = new QVBoxLayout(group);
	m_file_list = new QListWidget(group);
	m_file_list->setObjectName(QStringLiteral("files"));
	for (auto &item : m_items)
	{
		auto *entry = new QListWidgetItem(tr("%1  (sound: %2)").arg(fileName(*item.annotation), fileName(*item.sound)),
		                                  m_file_list);
		entry->setFlags(entry->flags() | Qt::ItemIsUserCheckable);
		entry->setCheckState(Qt::Checked);
	}
	m_file_list->setMaximumHeight(130);
	box->addWidget(m_file_list);
	connect(m_file_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *) { refresh(); });
	layout->addWidget(group);
}

void AnonymizeDialog::buildPartSection(QVBoxLayout *layout, TimeSpan selection, intptr_t focused_layer)
{
	auto *group = new QGroupBox(tr("Parts to anonymize"), this);
	auto *box = new QVBoxLayout(group);
	auto *radios = new QButtonGroup(group);

	const bool has_selection = selection.end > selection.start;
	if (!isBatch())
	{
		m_selection_radio = new QRadioButton(has_selection
			? tr("The selection: %1 – %2 s").arg(selection.start, 0, 'f', 3).arg(selection.end, 0, 'f', 3)
			: tr("The selection (select a part of the sound first)"), group);
		m_selection_radio->setObjectName(QStringLiteral("useSelection"));
		m_selection_radio->setEnabled(has_selection);
		radios->addButton(m_selection_radio);
		box->addWidget(m_selection_radio);
	}

	// Labelled intervals: the interval layers of the annotation(s).
	QStringList names;
	std::vector<intptr_t> indices;
	for (auto &item : m_items)
	{
		if (!item.annotation) continue;
		try { item.annotation->open(); } catch (...) { continue; }
		for (intptr_t i = 0; i < item.annotation->layer_count(); i++)
		{
			if (item.annotation->layer_has_instants(i)) continue;
			auto name = qstr(item.annotation->get_layer_label(i));
			if (isBatch() && names.contains(name)) continue;
			names << name;
			indices.push_back(i);
		}
	}

	if (!names.isEmpty())
	{
		auto *row = new QHBoxLayout;
		m_layer_radio = new QRadioButton(tr("Intervals of layer"), group);
		m_layer_radio->setObjectName(QStringLiteral("useLayer"));
		radios->addButton(m_layer_radio);
		row->addWidget(m_layer_radio);

		m_layer_combo = new QComboBox(group);
		m_layer_combo->setObjectName(QStringLiteral("layer"));
		for (int i = 0; i < names.size(); i++)
		{
			// One annotation: layers by position (names may repeat). Several: by name, which can be typed.
			auto text = isBatch() ? names[i] : tr("%1. %2").arg(indices[size_t(i)] + 1).arg(names[i]);
			m_layer_combo->addItem(text, qlonglong(indices[size_t(i)]));
		}
		m_layer_combo->setEditable(isBatch());
		m_layer_combo->setInsertPolicy(QComboBox::NoInsert);
		row->addWidget(m_layer_combo, 1);
		box->addLayout(row);

		// Default layer: the one used last time, or one whose name says what it is for, or the focused one.
		int index = -1;
		if (!last_settings.layer.isEmpty())
			index = names.indexOf(last_settings.layer);
		if (index < 0)
			index = int(names.indexOf(QRegularExpression(QStringLiteral("anon"), QRegularExpression::CaseInsensitiveOption)));
		if (index < 0 && !isBatch())
		{
			auto it = std::find(indices.begin(), indices.end(), focused_layer);
			if (it != indices.end()) index = int(it - indices.begin());
		}
		m_layer_combo->setCurrentIndex(std::max(0, index));

		auto *match_row = new QHBoxLayout;
		match_row->addSpacing(24);
		match_row->addWidget(new QLabel(tr("whose label"), group));
		m_match_combo = new QComboBox(group);
		m_match_combo->setObjectName(QStringLiteral("match"));
		m_match_combo->addItem(tr("is not empty"), int(LabelMatch::NonEmpty));
		m_match_combo->addItem(tr("is"), int(LabelMatch::Equals));
		m_match_combo->addItem(tr("contains"), int(LabelMatch::Contains));
		m_match_combo->addItem(tr("matches the regular expression"), int(LabelMatch::Regex));
		m_match_combo->setCurrentIndex(std::max(0, m_match_combo->findData(last_settings.match)));
		match_row->addWidget(m_match_combo);
		m_pattern_edit = new QLineEdit(last_settings.pattern, group);
		m_pattern_edit->setObjectName(QStringLiteral("pattern"));
		match_row->addWidget(m_pattern_edit, 1);
		box->addLayout(match_row);

		connect(m_layer_radio, &QRadioButton::toggled, this, [this](bool) { refresh(); });
		connect(m_layer_combo, &QComboBox::currentTextChanged, this, [this](const QString &) { refresh(); });
		connect(m_match_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });
		connect(m_pattern_edit, &QLineEdit::textChanged, this, [this](const QString &) { refresh(); });
	}

	m_parts_label = new QLabel(group);
	m_parts_label->setObjectName(QStringLiteral("parts"));
	m_parts_label->setWordWrap(true);
	m_parts_label->setForegroundRole(QPalette::PlaceholderText);
	box->addWidget(m_parts_label);

	// The selection, when there is one, is what the user most likely means.
	if (m_selection_radio && has_selection)
		m_selection_radio->setChecked(true);
	else if (m_layer_radio)
		m_layer_radio->setChecked(true);
	if (m_selection_radio)
		connect(m_selection_radio, &QRadioButton::toggled, this, [this](bool) { refresh(); });

	layout->addWidget(group);
}

void AnonymizeDialog::buildMethodSection(QVBoxLayout *layout)
{
	using Method = AnonymizationSpec::Method;
	auto *group = new QGroupBox(tr("Replace them with"), this);
	m_method_form = new QFormLayout(group);

	m_method_combo = new QComboBox(group);
	m_method_combo->setObjectName(QStringLiteral("method"));
	m_method_combo->addItem(tr("Silence"), int(Method::Silence));
	m_method_combo->addItem(tr("A tone (beep)"), int(Method::Tone));
	m_method_combo->addItem(tr("A formula"), int(Method::Formula));
	m_method_combo->addItem(tr("The low-pass filtered signal (muffled speech)"), int(Method::LowPass));
	m_method_combo->setCurrentIndex(std::max(0, m_method_combo->findData(last_settings.method)));
	m_method_form->addRow(tr("Method:"), m_method_combo);

	m_frequency_spin = new QDoubleSpinBox(group);
	m_frequency_spin->setObjectName(QStringLiteral("frequency"));
	m_frequency_spin->setRange(20, 20000);
	m_frequency_spin->setDecimals(0);
	m_frequency_spin->setSuffix(tr(" Hz"));
	m_frequency_spin->setValue(last_settings.frequency);
	m_method_form->addRow(tr("Frequency:"), m_frequency_spin);

	m_level_spin = new QDoubleSpinBox(group);
	m_level_spin->setObjectName(QStringLiteral("level"));
	m_level_spin->setRange(-60, 0);
	m_level_spin->setDecimals(1);
	m_level_spin->setSuffix(tr(" dB FS"));
	m_level_spin->setValue(last_settings.level);
	m_level_spin->setToolTip(tr("Peak level of the tone: 0 dB is full scale, -20 dB a tenth of it"));
	m_method_form->addRow(tr("Level:"), m_level_spin);

	m_formula_edit = new QLineEdit(last_settings.formula, group);
	m_formula_edit->setObjectName(QStringLiteral("formula"));
	m_formula_edit->setPlaceholderText(tr("e.g. 0.05 * sin(2*pi*500*t)"));
	m_method_form->addRow(tr("Formula:"), m_formula_edit);
	m_formula_help = new QLabel(tr("t is the time in seconds, x the original sample (from -1 to 1). Functions: sin, "
	                               "cos, tan, exp, log, sqrt, abs, pow, round...; constants: pi, e."), group);
	m_formula_help->setWordWrap(true);
	m_formula_help->setForegroundRole(QPalette::PlaceholderText);
	m_method_form->addRow(QString(), m_formula_help);

	m_cutoff_spin = new QDoubleSpinBox(group);
	m_cutoff_spin->setObjectName(QStringLiteral("cutoff"));
	m_cutoff_spin->setRange(50, 5000);
	m_cutoff_spin->setDecimals(0);
	m_cutoff_spin->setSuffix(tr(" Hz"));
	m_cutoff_spin->setValue(last_settings.cutoff);
	m_method_form->addRow(tr("Cutoff frequency:"), m_cutoff_spin);

	m_ramp_spin = new QDoubleSpinBox(group);
	m_ramp_spin->setObjectName(QStringLiteral("ramp"));
	m_ramp_spin->setRange(0, 100);
	m_ramp_spin->setDecimals(1);
	m_ramp_spin->setSuffix(tr(" ms"));
	m_ramp_spin->setValue(last_settings.ramp_ms);
	m_ramp_spin->setToolTip(tr("The replacement fades in just before each part and out just after it, so that the "
	                           "whole part is hidden without a click. 0 switches abruptly."));
	m_method_form->addRow(tr("Fade:"), m_ramp_spin);

	m_method_info = new QLabel(group);
	m_method_info->setWordWrap(true);
	m_method_info->setForegroundRole(QPalette::PlaceholderText);
	m_method_form->addRow(QString(), m_method_info);

	connect(m_method_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
		onMethodChanged();
	});
	for (auto *spin : { m_frequency_spin, m_level_spin, m_cutoff_spin, m_ramp_spin })
		connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { refresh(); });
	connect(m_formula_edit, &QLineEdit::textChanged, this, [this](const QString &) { refresh(); });

	layout->addWidget(group);
}

void AnonymizeDialog::buildAnnotationSection(QVBoxLayout *layout)
{
	if (!hasAnnotations())
		return;

	m_annotation_group = new QGroupBox(tr("Write a copy of the annotation, bound to the new sound"), this);
	m_annotation_group->setObjectName(QStringLiteral("annotation"));
	m_annotation_group->setCheckable(true);
	m_annotation_group->setChecked(last_settings.write_annotation);
	auto *form = new QFormLayout(m_annotation_group);

	m_masking_combo = new QComboBox(m_annotation_group);
	m_masking_combo->setObjectName(QStringLiteral("masking"));
	m_masking_combo->addItem(tr("Keep them"), int(LabelMasking::Keep));
	m_masking_combo->addItem(tr("Replace those of the events inside the parts"), int(LabelMasking::Inside));
	m_masking_combo->addItem(tr("Replace those of the events that overlap the parts"), int(LabelMasking::Overlapping));
	m_masking_combo->setCurrentIndex(std::max(0, m_masking_combo->findData(last_settings.masking)));
	m_masking_combo->setToolTip(tr("Labels of the anonymized parts, such as the transcription of a name, may reveal "
	                               "as much as the sound. The layer that marks the parts is copied as it is."));
	form->addRow(tr("Labels:"), m_masking_combo);

	m_replacement_edit = new QLineEdit(last_settings.replacement, m_annotation_group);
	m_replacement_edit->setObjectName(QStringLiteral("replacement"));
	form->addRow(tr("Replace with:"), m_replacement_edit);

	connect(m_annotation_group, &QGroupBox::toggled, this, [this](bool) { refresh(); });
	connect(m_masking_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
		m_replacement_edit->setEnabled(masking() != LabelMasking::Keep);
		refresh();
	});
	m_replacement_edit->setEnabled(masking() != LabelMasking::Keep);

	layout->addWidget(m_annotation_group);
}

void AnonymizeDialog::buildOutputSection(QVBoxLayout *layout)
{
	auto *group = new QGroupBox(tr("Output"), this);
	auto *form = new QFormLayout(group);

	m_suffix_edit = new QLineEdit(last_settings.suffix, group);
	m_suffix_edit->setObjectName(QStringLiteral("suffix"));
	form->addRow(tr("Add to the names:"), m_suffix_edit);

	m_format_combo = new QComboBox(group);
	m_format_combo->setObjectName(QStringLiteral("format"));
	m_format_combo->addItem(tr("Same as the source"), -1);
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
	m_format_combo->setCurrentIndex(std::max(0, m_format_combo->findData(last_settings.format)));
	m_format_combo->setToolTip(tr("Lossy formats (Ogg Vorbis, MP3) are not recommended for phonetic analysis"));
	form->addRow(tr("Sound format:"), m_format_combo);

	m_names_label = new QLabel(group);
	m_names_label->setObjectName(QStringLiteral("names"));
	m_names_label->setWordWrap(true);
	m_names_label->setForegroundRole(QPalette::PlaceholderText);
	form->addRow(QString(), m_names_label);

	connect(m_suffix_edit, &QLineEdit::textChanged, this, [this](const QString &) { refresh(); });
	connect(m_format_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });

	layout->addWidget(group);
}


//----------------------------------------------------------------------------------------------------------------------

std::vector<AnonymizeItem> AnonymizeDialog::items() const
{
	if (!m_file_list)
		return m_items;

	std::vector<AnonymizeItem> list;
	for (int i = 0; i < m_file_list->count() && i < int(m_items.size()); i++)
	{
		if (m_file_list->item(i)->checkState() == Qt::Checked)
			list.push_back(m_items[size_t(i)]);
	}
	return list;
}

bool AnonymizeDialog::hasAnnotations() const
{
	return std::any_of(m_items.begin(), m_items.end(), [](auto &item) { return bool(item.annotation); });
}

bool AnonymizeDialog::useSelection() const
{
	return m_selection_radio && m_selection_radio->isChecked();
}

LabelMatch AnonymizeDialog::labelMatch() const
{
	return m_match_combo ? LabelMatch(m_match_combo->currentData().toInt()) : LabelMatch::NonEmpty;
}

intptr_t AnonymizeDialog::layerIndex(const Annotation &annot) const
{
	if (!m_layer_combo)
		return -1;

	if (!isBatch())
	{
		// The item of the combo, unless the text was changed (it is not editable for one annotation).
		bool ok = false;
		auto index = m_layer_combo->currentData().toLongLong(&ok);
		return ok ? intptr_t(index) : -1;
	}

	auto name = ustr(m_layer_combo->currentText().trimmed());
	for (intptr_t i = 0; i < annot.layer_count(); i++)
	{
		if (!annot.layer_has_instants(i) && annot.get_layer_label(i) == name)
			return i;
	}
	return -1;
}

std::vector<TimeSpan> AnonymizeDialog::spans(const AnonymizeItem &item, intptr_t *layer, QString *problem) const
{
	if (layer) *layer = -1;
	auto fail = [problem](const QString &why) {
		if (problem) *problem = why;
		return std::vector<TimeSpan>();
	};

	if (useSelection())
		return { m_selection };

	if (!m_layer_radio || !m_layer_radio->isChecked())
		return fail(tr("there is no selection"));
	if (!item.annotation)
		return fail(tr("there is no annotation"));

	try
	{
		item.annotation->open();
		auto index = layerIndex(*item.annotation);
		if (index < 0)
			return fail(tr("no interval layer named “%1”").arg(m_layer_combo->currentText().trimmed()));
		if (layer) *layer = index;
		auto list = find_labelled_spans(*item.annotation, index, labelMatch(), ustr(m_pattern_edit->text()));
		if (list.empty())
			return fail(tr("no label matches"));
		return list;
	}
	catch (std::exception &e)
	{
		return fail(errorText(e));
	}
}

AnonymizationSpec AnonymizeDialog::spec() const
{
	AnonymizationSpec spec;
	spec.method = AnonymizationSpec::Method(m_method_combo->currentData().toInt());
	spec.tone_frequency = m_frequency_spin->value();
	spec.tone_level = m_level_spin->value();
	spec.formula = ustr(m_formula_edit->text().trimmed());
	spec.cutoff = m_cutoff_spin->value();
	spec.ramp = m_ramp_spin->value() / 1000;
	return spec;
}

bool AnonymizeDialog::writeAnnotation() const
{
	return m_annotation_group && m_annotation_group->isChecked();
}

LabelMasking AnonymizeDialog::masking() const
{
	return m_masking_combo ? LabelMasking(m_masking_combo->currentData().toInt()) : LabelMasking::Keep;
}

String AnonymizeDialog::replacement() const
{
	return m_replacement_edit ? ustr(m_replacement_edit->text()) : String();
}

String AnonymizeDialog::suffix() const
{
	return ustr(m_suffix_edit->text().trimmed());
}

Sound::Format AnonymizeDialog::outputFormat(const Sound &sound) const
{
	int chosen = m_format_combo->currentData().toInt();
	if (chosen >= 0)
		return Sound::Format(chosen);

	try
	{
		auto fmt = sound_format_from_path(sound.path());
		if (runtimeSupports(fmt))
			return fmt;
	}
	catch (...)
	{
	}
	return Sound::Format::WAV;
}

String AnonymizeDialog::soundOutputPath(const Sound &sound) const
{
	String name = filesystem::strip_ext(filesystem::base_name(sound.path()));
	name.append(suffix());
	name.append(Sound::extension_for(outputFormat(sound)));
	return unique_path(filesystem::join(filesystem::directory_name(sound.path()), name));
}

String AnonymizeDialog::annotationOutputPath(const Annotation &annot) const
{
	auto base = filesystem::base_name(annot.path());
	auto stem = filesystem::strip_ext(base);
	String name = stem;
	name.append(suffix());
	name.append(base.right(base.size() - stem.size()));   // the source's extension, as it is spelled
	return unique_path(filesystem::join(filesystem::directory_name(annot.path()), name));
}


//----------------------------------------------------------------------------------------------------------------------

void AnonymizeDialog::onMethodChanged()
{
	using Method = AnonymizationSpec::Method;
	auto method = Method(m_method_combo->currentData().toInt());
	m_method_form->setRowVisible(m_frequency_spin, method == Method::Tone);
	m_method_form->setRowVisible(m_level_spin, method == Method::Tone);
	m_method_form->setRowVisible(m_formula_edit, method == Method::Formula);
	m_method_form->setRowVisible(m_formula_help, method == Method::Formula);
	m_method_form->setRowVisible(m_cutoff_spin, method == Method::LowPass);

	switch (method)
	{
		case Method::Silence:
			m_method_info->setText(tr("The parts become silent."));
			break;
		case Method::Tone:
			m_method_info->setText(tr("The parts are replaced by a pure tone, the usual “beep”."));
			break;
		case Method::Formula:
			m_method_info->setText(tr("The parts are replaced by the value of the formula at each sample."));
			break;
		case Method::LowPass:
			m_method_info->setText(tr("Only the frequencies below the cutoff are kept: the melody, rhythm and loudness "
			                          "of speech remain, but the words become unintelligible. Listen to the result, "
			                          "and lower the cutoff if they can still be made out."));
			break;
	}
	if (m_ok_button) adjustSize();
	refresh();
}

void AnonymizeDialog::refresh()
{
	if (!m_ok_button) return;   // still being built

	if (m_layer_combo)
	{
		bool layers = m_layer_radio->isChecked();
		m_layer_combo->setEnabled(layers);
		m_match_combo->setEnabled(layers);
		m_pattern_edit->setEnabled(layers && labelMatch() != LabelMatch::NonEmpty);
	}

	// Names of the copies, after the first item.
	auto list = items();
	if (!list.empty() && !suffix().empty())
	{
		auto &first = list.front();
		QStringList names { qstr(filesystem::base_name(soundOutputPath(*first.sound))) };
		if (first.annotation && writeAnnotation())
			names << qstr(filesystem::base_name(annotationOutputPath(*first.annotation)));
		auto text = tr("Writes %1 next to the source").arg(names.join(tr(" and ")));
		if (isBatch()) text = tr("For instance, writes %1 next to the source").arg(names.join(tr(" and ")));
		m_names_label->setText(text);
	}
	else
	{
		m_names_label->clear();
	}

	m_ok_button->setEnabled(false);
	m_count_timer->start();
}

void AnonymizeDialog::countParts()
{
	auto list = items();

	// The parts, and the problems of the files without any.
	intptr_t total = 0;
	double duration = 0;
	int files = 0;
	QStringList problems;
	for (auto &item : list)
	{
		QString problem;
		auto found = normalize_spans(spans(item, nullptr, &problem), item.sound->duration());
		if (found.empty())
		{
			problems << (isBatch() ? tr("%1: %2").arg(fileName(item.annotation ? (Document&) *item.annotation
			                                                                   : (Document&) *item.sound), problem)
			                       : problem);
			continue;
		}
		files++;
		total += intptr_t(found.size());
		for (auto &span : found) duration += span.end - span.start;
	}
	m_parts_found = (total > 0);

	QString text;
	if (total > 0)
	{
		text = (total == 1) ? tr("1 part, %1 s").arg(duration, 0, 'f', 2)
		                    : tr("%1 parts, %2 s in all").arg(total).arg(duration, 0, 'f', 2);
		if (isBatch())
			text += (files == 1) ? tr(", in 1 file") : tr(", in %1 files").arg(files);
		text += QStringLiteral(".");
		if (!problems.isEmpty())
		{
			const int shown = 3;
			auto head = problems.mid(0, shown).join(QStringLiteral("; "));
			head += (problems.size() > shown) ? QStringLiteral("; …") : QStringLiteral(".");
			text += QStringLiteral(" ") + tr("Skipped: %1").arg(head);
		}
	}
	m_parts_label->setText(text);
	m_parts_label->setVisible(!text.isEmpty());

	// Validation.
	QString error;
	auto method = spec();
	if (list.empty())
	{
		error = tr("Tick at least one file.");
	}
	else if (m_layer_radio && m_layer_radio->isChecked() && labelMatch() != LabelMatch::NonEmpty &&
	         m_pattern_edit->text().trimmed().isEmpty())
	{
		error = tr("Enter the label to look for.");
	}
	else if (!m_parts_found)
	{
		error = problems.isEmpty() ? tr("There is nothing to anonymize.")
		                           : tr("Nothing to anonymize: %1.").arg(problems.mid(0, 3).join(QStringLiteral("; ")));
	}
	else if (suffix().empty() || suffix().contains('/') || suffix().contains('\\'))
	{
		error = tr("Enter a suffix for the names of the copies, without slashes.");
	}
	else
	{
		for (auto &item : list)
		{
			try
			{
				validate_anonymization(method, item.sound->sample_rate());
			}
			catch (std::exception &e)
			{
				error = errorText(e);
				if (isBatch()) error = fileName(*item.sound) + QStringLiteral(": ") + error;
				break;
			}
		}
	}
	m_error->setText(error);
	m_error->setVisible(!error.isEmpty());
	m_ok_button->setEnabled(error.isEmpty());

	// These texts take one or several lines: without more room, the fields would be squeezed. Later, because the layouts
	// that contain them are not up to date yet.
	QTimer::singleShot(0, this, [this]() {
		const int needed = std::min(hasHeightForWidth() ? heightForWidth(width()) : sizeHint().height(),
		                            int(screen()->availableGeometry().height() * 0.9));
		if (isVisible() && height() < needed)
			resize(width(), needed);
	});
}

void AnonymizeDialog::rememberSettings() const
{
	if (m_layer_combo)
	{
		auto text = m_layer_combo->currentText().trimmed();
		// One annotation shows "2. name": keep the name.
		if (!isBatch()) text = text.section(QStringLiteral(". "), 1);
		last_settings.layer = text;
		last_settings.match = m_match_combo->currentData().toInt();
		last_settings.pattern = m_pattern_edit->text();
	}
	last_settings.method = m_method_combo->currentData().toInt();
	last_settings.frequency = m_frequency_spin->value();
	last_settings.level = m_level_spin->value();
	last_settings.formula = m_formula_edit->text();
	last_settings.cutoff = m_cutoff_spin->value();
	last_settings.ramp_ms = m_ramp_spin->value();
	if (m_annotation_group)
	{
		last_settings.write_annotation = m_annotation_group->isChecked();
		last_settings.masking = m_masking_combo->currentData().toInt();
		last_settings.replacement = m_replacement_edit->text();
	}
	last_settings.suffix = m_suffix_edit->text();
	last_settings.format = m_format_combo->currentData().toInt();
}


//----------------------------------------------------------------------------------------------------------------------

namespace {

Document *projectDocument(Project *project, const String &path)
{
	auto &files = project->files();
	auto it = files.find(path);
	return it == files.end() ? nullptr : it->second.get();
}

int runAnonymization(QWidget *parent, AnonymizeDialog &dlg)
{
	if (dlg.exec() != QDialog::Accepted)
		return 0;

	auto *project = Project::get();
	const auto spec = dlg.spec();
	const bool write_annotation = dlg.writeAnnotation();
	const auto masking = dlg.masking();
	const auto replacement = dlg.replacement();

	struct Job
	{
		AnonymizeItem item;
		std::vector<TimeSpan> spans;
		intptr_t layer = -1;
		String sound_path;
		Sound::Format format = Sound::Format::WAV;
		Handle<Sound> result;
		SoundProcessingReport report;
		QString error;
	};

	// The parts are found here, on the GUI thread: only the sounds are written in the background.
	std::vector<Job> jobs;
	QStringList skipped;
	for (auto &item : dlg.items())
	{
		Job job;
		job.item = item;
		QString problem;
		job.spans = normalize_spans(dlg.spans(item, &job.layer, &problem), item.sound->duration());
		if (job.spans.empty())
		{
			skipped << QObject::tr("%1: %2").arg(fileName(item.annotation ? (Document&) *item.annotation
			                                                               : (Document&) *item.sound), problem);
			continue;
		}
		job.format = dlg.outputFormat(*item.sound);
		job.sound_path = dlg.soundOutputPath(*item.sound);
		jobs.push_back(std::move(job));
	}
	if (jobs.empty())
	{
		QMessageBox::warning(parent, QObject::tr("Anonymize"),
			QObject::tr("There is nothing to anonymize:\n\n%1").arg(skipped.join(QStringLiteral("\n"))));
		return 0;
	}

	bool cancelled = !runInBackground(parent, QObject::tr("Anonymize"), jobs.size(),
		[&](size_t i) { return fileName(*jobs[i].item.sound); },
		[&](size_t i, const std::function<bool(double)> &progress) {
			auto &job = jobs[i];
			try
			{
				job.result = anonymize_sound(*job.item.sound, job.spans, spec, job.sound_path, job.format, progress,
				                             &job.report);
			}
			catch (ProcessingCancelled &)
			{
				throw;
			}
			catch (std::exception &e)
			{
				job.error = errorText(e);
			}
		});

	// Add the copies to the project, next to their sources, and bind the annotations to the new sounds.
	int count = 0;
	Handle<Document> added;   // the copy of the annotation, if there is one
	intptr_t parts = 0, labels = 0;
	QStringList errors, clipped, written;
	for (auto &job : jobs)
	{
		if (!job.error.isEmpty())
		{
			errors << QStringLiteral("%1: %2").arg(fileName(*job.item.sound), job.error);
			continue;
		}
		if (!job.result)
			continue;

		if (auto doc = project->add_derived_file(job.sound_path, *job.item.sound))
			added = std::move(doc);
		auto *new_sound = dynamic_cast<Sound *>(projectDocument(project, job.sound_path));
		written << qstr(filesystem::base_name(job.sound_path));
		count++;
		parts += intptr_t(job.spans.size());

		if (job.report.clipped_samples > 0)
		{
			clipped << QObject::tr("%1: %2 samples clipped").arg(qstr(filesystem::base_name(job.sound_path)))
			                                                .arg(job.report.clipped_samples);
		}

		auto &annot = job.item.annotation;
		if (!write_annotation || !annot)
			continue;

		try
		{
			auto annot_path = dlg.annotationOutputPath(*annot);
			intptr_t masked = 0;
			auto staged = anonymize_annotation(*annot, job.spans, masking, replacement, job.layer, annot_path,
			                                   Annotation::Type::Undefined, &masked);
			labels += masked;

			if (auto doc = project->add_derived_file(annot_path, *annot))
				added = std::move(doc);
			if (auto *new_annot = dynamic_cast<Annotation *>(projectDocument(project, annot_path)))
			{
				// TextGrids have no room for properties: copy them over (native annotations already have them).
				for (auto &p : staged->properties())
					new_annot->add_property(p, false);
				if (!staged->description().empty())
					new_annot->set_description(staged->description(), false);
				if (new_sound)
					new_annot->set_sound(Handle<Sound>(new_sound));
			}
			written << qstr(filesystem::base_name(annot_path));
		}
		catch (std::exception &e)
		{
			errors << QStringLiteral("%1: %2").arg(fileName(*annot), errorText(e));
		}
	}
	if (count > 0)
	{
		project->modify();
		project->notify_update();
	}

	if (!errors.isEmpty())
	{
		QMessageBox::warning(parent, QObject::tr("Anonymize"),
			QObject::tr("Some files could not be anonymized:\n\n%1").arg(errors.join(QStringLiteral("\n"))));
	}
	if (!clipped.isEmpty())
	{
		QMessageBox::warning(parent, QObject::tr("Anonymize"),
			QObject::tr("The replacement went beyond full scale and was clipped:\n\n%1\n\nChoose a lower level or a "
			            "smaller formula.").arg(clipped.join(QStringLiteral("\n"))));
	}
	if (count > 0)
	{
		QString text;
		auto part_text = (parts == 1) ? QObject::tr("1 part") : QObject::tr("%1 parts").arg(parts);
		if (jobs.size() == 1 && skipped.isEmpty())
			text = QObject::tr("Anonymized %1. Written: %2.").arg(part_text, written.join(QStringLiteral(", ")));
		else
			text = (count == 1) ? QObject::tr("Anonymized %1 in 1 file.").arg(part_text)
			                    : QObject::tr("Anonymized %1 in %2 files.").arg(part_text).arg(count);
		if (write_annotation && masking != LabelMasking::Keep)
			text += QStringLiteral(" ") + ((labels == 1) ? QObject::tr("1 label replaced.")
			                                             : QObject::tr("%1 labels replaced.").arg(labels));
		if (cancelled && count < int(jobs.size()))
			text += QStringLiteral(" ") + QObject::tr("Canceled before the other files.");
		if (!skipped.isEmpty())
			text += QStringLiteral("\n\n") + QObject::tr("Skipped:\n%1").arg(skipped.join(QStringLiteral("\n")));
		text += QStringLiteral("\n\n") + QObject::tr("Listen to the result before you share it.");
		QMessageBox::information(parent, QObject::tr("Anonymize"), text);
	}

	// As for processed sounds, a single copy is opened, but not a batch.
	if (jobs.size() == 1 && added)
	{
		if (auto *window = MainWindow::instance())
			window->openDocument(added.get());
	}

	return count;
}

} // namespace


int anonymizeFromView(QWidget *parent, const Handle<Sound> &sound, const Handle<Annotation> &annotation,
                      TimeSpan selection, intptr_t layer)
{
	if (!sound || !sound->has_path())
		return 0;

	AnonymizeDialog dlg(parent, AnonymizeItem { sound, annotation }, selection, layer);
	return runAnonymization(parent, dlg);
}


int anonymizeAnnotations(QWidget *parent, std::vector<Handle<Annotation>> annotations)
{
	if (annotations.empty())
	{
		for (auto &annot : Project::get()->get_annotations())
			annotations.push_back(annot);
	}

	std::vector<AnonymizeItem> items;
	for (auto &annot : annotations)
	{
		if (annot && annot->has_path() && annot->has_sound() && annot->sound()->has_path())
			items.push_back({ annot->sound(), annot });
	}
	if (items.empty())
	{
		QMessageBox::warning(parent, QObject::tr("Anonymize"),
			QObject::tr("There is no annotation bound to a sound to anonymize. Open a sound to anonymize a part of it "
			            "that you select, or bind the annotation to its sound first."));
		return 0;
	}

	// One annotation: the same as from its view, without a selection.
	if (items.size() == 1)
	{
		AnonymizeDialog dlg(parent, items.front(), TimeSpan(), -1);
		return runAnonymization(parent, dlg);
	}

	AnonymizeDialog dlg(parent, std::move(items));
	return runAnonymization(parent, dlg);
}

} // namespace phonometrica
