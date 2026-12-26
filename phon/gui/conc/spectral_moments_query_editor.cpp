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
 * Created: 11/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QButtonGroup>
#include <QGridLayout>
#include <QLabel>
#include <QMessageBox>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/conc/query_progress_dialog.hpp>
#include <QToolButton>
#include <phon/gui/conc/spectral_moments_query_editor.hpp>
#include <phon/gui/conc/query_editor_kit.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

int SpectralMomentsQueryEditor::s_query_id = 0;

SpectralMomentsQueryEditor::SpectralMomentsQueryEditor(QWidget *parent) :
	SpectralMomentsQueryEditor(Handle<SpectralMomentsQuery>::make(nullptr, String()), parent) {}

SpectralMomentsQueryEditor::SpectralMomentsQueryEditor(Handle<SpectralMomentsQuery> query, QWidget *parent) :
	QDialog(parent), m_query(std::move(query))
{
	setWindowTitle(tr("Measure spectral shape..."));
	setupUi();
	query_kit::fitDialog(this);
	if (!m_query->empty()) loadQuery();
	m_constraints->focusFirst();
}

void SpectralMomentsQueryEditor::setupUi()
{
	m_name_edit = new QLineEdit;
	m_name_edit->setPlaceholderText(tr("Query %1").arg(++s_query_id));
	auto *main_layout = query_kit::setupDialog(this, m_name_edit, QStringLiteral("acoustic_queries#spectral-shape-queries"));

	// Search and measurement settings on the left, the files to search on the right.
	main_layout->addWidget(query_kit::makeColumns({createSearchPanel(), createSpectralMomentsSettingsPanel(), createContextPanel(), m_script_section = new QueryScriptSection}, {createFileSelector(), createMetadataPanel()}), 1);
	query_kit::addIpaKeyboard(this, main_layout, m_constraints);
	main_layout->addWidget(createButtonPanel());
}

QWidget *SpectralMomentsQueryEditor::createSearchPanel()
{
	auto *group = new QuerySection(tr("Search constraints"));
	auto *outer = new QVBoxLayout(group->body());
	m_constraints = new ConstraintListWidget(group);
	connect(m_constraints, &ConstraintListWidget::searchRequested, this, &SpectralMomentsQueryEditor::onExecute);
	connect(m_constraints, &ConstraintListWidget::modified, this, [this]() {
		if (m_save_btn) m_save_btn->setEnabled(true);
		if (m_save_as_btn) m_save_as_btn->setEnabled(true);
	});
	outer->addWidget(m_constraints);

	// Reference constraint
	auto *ref_layout = new QHBoxLayout;
	ref_layout->addWidget(new QLabel(tr("Reference constraint:")));
	m_ref_constraint = new QSpinBox;
	m_ref_constraint->setRange(1, 1);
	m_ref_constraint->setToolTip(tr("Constraint used for context extraction and acoustic measurements"));
	ref_layout->addWidget(m_ref_constraint);
	ref_layout->addStretch();

	m_duration_check = new QCheckBox(tr("Add target duration(s)"));
	m_duration_check->setToolTip(tr("Add a column with the duration of each target's event"));
	m_duration_s = new QRadioButton(tr("s"));
	m_duration_ms = new QRadioButton(tr("ms"));
	m_duration_s->setChecked(true);
	m_duration_s->setEnabled(false);
	m_duration_ms->setEnabled(false);
	ref_layout->addWidget(m_duration_check);
	ref_layout->addWidget(m_duration_s);
	ref_layout->addWidget(m_duration_ms);
	connect(m_duration_check, &QCheckBox::toggled, this, [this](bool on) {
		m_duration_s->setEnabled(on);
		m_duration_ms->setEnabled(on);
	});

	outer->addLayout(ref_layout);
	m_constraints->setReferenceSelector(m_ref_constraint);

	return group;
}

// Show a window type in the window menu.
static void selectWindowType(QComboBox *combo, speech::WindowType wt)
{
	switch (wt) {
		case speech::WindowType::Hann:        combo->setCurrentText("Hann"); break;
		case speech::WindowType::Gaussian:    combo->setCurrentText("Gaussian"); break;
		case speech::WindowType::Blackman:    combo->setCurrentText("Blackman"); break;
		case speech::WindowType::Bartlett:    combo->setCurrentText("Bartlett"); break;
		case speech::WindowType::Rectangular: combo->setCurrentText("Rectangular"); break;
		default:                              combo->setCurrentText("Hamming"); break;
	}
}

QWidget *SpectralMomentsQueryEditor::createSpectralMomentsSettingsPanel()
{
	// The values a new query has (spectral_moments_query.hpp), shown until a query is loaded.
	auto defaults = Handle<SpectralMomentsQuery>::make(nullptr, String());
	auto *group = new QuerySection(tr("Spectral shape"));
	auto *outer = new QVBoxLayout(group->body());

	// ── Analysis parameters ──────────────────────────────────────────────
	auto *param_row1 = new QHBoxLayout;
	param_row1->addWidget(new QLabel(tr("Window (s):")));
	m_window_duration_edit = new QLineEdit(QString::number(defaults->window_duration()));
	m_window_duration_edit->setFixedWidth(70);
	m_window_duration_edit->setToolTip(tr("Analysis window duration in seconds (default 25 ms for fricatives)"));
	param_row1->addWidget(m_window_duration_edit);

	param_row1->addSpacing(10);
	param_row1->addWidget(new QLabel(tr("Window type:")));
	m_window_type_combo = new QComboBox;
	m_window_type_combo->addItems({"Gaussian", "Hamming", "Hann", "Blackman", "Bartlett", "Rectangular"});
	selectWindowType(m_window_type_combo, defaults->window_type());
	m_window_type_combo->setFixedWidth(110);
	param_row1->addWidget(m_window_type_combo);

	param_row1->addSpacing(10);
	param_row1->addWidget(new QLabel(tr("Frames:")));
	m_frames_edit = new QLineEdit(QString::number(defaults->frame_count()));
	m_frames_edit->setFixedWidth(50);
	m_frames_edit->setToolTip(tr("Number of overlapping windows whose spectra are averaged (Welch's method). The "
	                             "windows overlap by half and are centered on the measurement point, so that n "
	                             "frames span window × (n + 1) / 2. Averaging makes the measures less noisy, "
	                             "flatness in particular. 1 = a single window."));
	param_row1->addWidget(m_frames_edit);
	m_keep_inside_check = new QCheckBox(tr("Keep frames inside the interval"));
	m_keep_inside_check->setChecked(defaults->keep_frames_inside());
	m_keep_inside_check->setToolTip(tr("Do not measure outside the matched interval: near its boundaries, the frames are "
	                                   "moved inside the interval, and an interval shorter than the frames is not "
	                                   "measured. Otherwise, the frames include the neighboring sounds."));
	param_row1->addWidget(m_keep_inside_check);
	param_row1->addStretch();
	outer->addLayout(param_row1);

	auto *param_row2 = new QHBoxLayout;
	param_row2->addWidget(new QLabel(tr("Min freq (Hz):")));
	m_min_freq_edit = new QLineEdit(QString::number(defaults->min_frequency()));
	m_min_freq_edit->setFixedWidth(70);
	param_row2->addWidget(m_min_freq_edit);

	param_row2->addSpacing(10);
	param_row2->addWidget(new QLabel(tr("Max freq (Hz):")));
	m_max_freq_edit = new QLineEdit(QString::number(defaults->max_frequency()));
	m_max_freq_edit->setFixedWidth(70);
	m_max_freq_edit->setToolTip(tr("0 = Nyquist frequency"));
	param_row2->addWidget(m_max_freq_edit);

	param_row2->addSpacing(10);
	m_preemph_check = new QCheckBox(tr("Pre-emphasis (Hz):"));
	m_preemph_check->setChecked(defaults->use_preemphasis());
	m_preemph_check->setToolTip(tr("Apply 6 dB/octave pre-emphasis to compensate for spectral tilt"));
	param_row2->addWidget(m_preemph_check);
	m_preemph_edit = new QLineEdit(QString::number(defaults->preemphasis()));
	m_preemph_edit->setFixedWidth(50);
	m_preemph_edit->setToolTip(tr("Pre-emphasis threshold frequency in Hz"));
	param_row2->addWidget(m_preemph_edit);
	param_row2->addStretch();
	outer->addLayout(param_row2);

	connect(m_preemph_check, &QCheckBox::toggled, m_preemph_edit, &QLineEdit::setEnabled);

	// ── Moment selection ────────────────────────────────────────────────
	auto *moment_row = new QHBoxLayout;
	moment_row->addWidget(new QLabel(tr("Output:")));
	m_cog_check = new QCheckBox(tr("COG"));
	m_spread_check = new QCheckBox(tr("Spread"));
	m_skewness_check = new QCheckBox(tr("Skewness"));
	m_kurtosis_check = new QCheckBox(tr("Kurtosis"));
	m_flatness_check = new QCheckBox(tr("Flatness"));
	m_flatness_check->setToolTip(tr("Spectral flatness (Wiener entropy): the ratio of the geometric mean to the "
	                                "arithmetic mean of the power in the frequency range. Close to 0 dB (a ratio "
	                                "close to 1) for noise, lower for a peaky spectrum (harmonics, formants)."));
	m_flatness_scale_combo = new QComboBox;
	m_flatness_scale_combo->addItem(tr("dB"));
	m_flatness_scale_combo->addItem(tr("ratio (0-1)"));
	m_flatness_scale_combo->setToolTip(tr("Scale of flatness: in dB (10 log10 of the ratio, 0 dB at most), or as the "
	                                      "ratio itself, between 0 and 1 (e.g. for a beta regression)."));
	connect(m_flatness_check, &QCheckBox::toggled, m_flatness_scale_combo, &QComboBox::setEnabled);
	m_cog_check->setChecked(true);
	m_spread_check->setChecked(true);
	m_skewness_check->setChecked(true);
	m_kurtosis_check->setChecked(true);
	m_flatness_check->setChecked(true);
	moment_row->addWidget(m_cog_check);
	moment_row->addWidget(m_spread_check);
	moment_row->addWidget(m_skewness_check);
	moment_row->addWidget(m_kurtosis_check);
	moment_row->addWidget(m_flatness_check);
	moment_row->addWidget(m_flatness_scale_combo);
	moment_row->addStretch();
	outer->addLayout(moment_row);

	// ── Measurement location ────────────────────────────────────────────
	auto *loc_row = new QHBoxLayout;
	loc_row->addWidget(new QLabel(tr("Measurement:")));
	m_midpoint_radio = new QRadioButton(tr("Midpoint"));
	m_npoint_radio = new QRadioButton(tr("N-point (%)"));
	m_midpoint_radio->setChecked(true);
	loc_row->addWidget(m_midpoint_radio);
	loc_row->addWidget(m_npoint_radio);
	m_npoint_edit = new QLineEdit;
	m_npoint_edit->setPlaceholderText(query_kit::defaultPointsText());
	m_npoint_edit->setEnabled(false);
	m_npoint_edit->setFixedWidth(120);
	loc_row->addWidget(m_npoint_edit);
	loc_row->addSpacing(10);
	m_step_radio = new QRadioButton(tr("Every (ms)"));
	m_step_radio->setToolTip(tr("Measure at regular intervals across each match. The number of points varies "
	                            "with the duration of the match, so the results are always in long format."));
	loc_row->addWidget(m_step_radio);
	m_step_edit = new QLineEdit;
	m_step_edit->setPlaceholderText("5");
	m_step_edit->setEnabled(false);
	m_step_edit->setFixedWidth(50);
	loc_row->addWidget(m_step_edit);
	loc_row->addStretch();
	outer->addLayout(loc_row);
	auto *location_group = new QButtonGroup(this);
	location_group->addButton(m_midpoint_radio);
	location_group->addButton(m_npoint_radio);
	location_group->addButton(m_step_radio);

	// Output format
	auto *fmt_row = new QHBoxLayout;
	fmt_row->addWidget(new QLabel(tr("Format:")));
	m_wide_radio = new QRadioButton(tr("Wide (one row per match)"));
	m_long_radio = new QRadioButton(tr("Long (one row per time point)"));
	m_wide_radio->setChecked(true);
	m_wide_radio->setEnabled(false);
	m_long_radio->setEnabled(false);
	m_average_check = new QCheckBox(tr("Add average"));
	m_average_check->setEnabled(false);
	fmt_row->addWidget(m_wide_radio);
	fmt_row->addWidget(m_average_check);
	fmt_row->addSpacing(15);
	fmt_row->addWidget(m_long_radio);
	fmt_row->addStretch();
	outer->addLayout(fmt_row);
	auto *format_group = new QButtonGroup(this);
	format_group->addButton(m_wide_radio);
	format_group->addButton(m_long_radio);

	connect(m_midpoint_radio, &QRadioButton::toggled, this, [this](bool on) {
		if (on) { m_npoint_edit->clear(); m_npoint_edit->setEnabled(false);
			m_wide_radio->setEnabled(false); m_long_radio->setEnabled(false); m_average_check->setEnabled(false); }
	});
	connect(m_npoint_radio, &QRadioButton::toggled, this, [this](bool on) {
		if (on) { m_npoint_edit->setText(query_kit::defaultPointsText()); m_npoint_edit->setEnabled(true);
			m_wide_radio->setEnabled(true); m_long_radio->setEnabled(true);
			m_average_check->setEnabled(m_wide_radio->isChecked()); }
	});
	connect(m_step_radio, &QRadioButton::toggled, this, [this](bool on) {
		if (on) {
			if (m_step_edit->text().trimmed().isEmpty()) m_step_edit->setText(query_kit::defaultStepText());
			m_step_edit->setEnabled(true);
			m_npoint_edit->clear(); m_npoint_edit->setEnabled(false);
			// The number of points varies across matches: only the long format is possible.
			m_long_radio->setChecked(true);
			m_wide_radio->setEnabled(false); m_long_radio->setEnabled(false); m_average_check->setEnabled(false);
		}
		else { m_step_edit->setEnabled(false); }
	});
	connect(m_wide_radio, &QRadioButton::toggled, this, [this](bool on) {
		m_average_check->setEnabled(on && m_npoint_radio->isChecked());
	});

	// ── Row: output options ──────────────────────────────────────────────
	auto *opt_row = new QHBoxLayout;
	m_time_check = new QCheckBox(tr("Add measurement time"));
	m_time_check->setToolTip(tr("Include the absolute time (seconds) at which each measurement was taken"));
	opt_row->addWidget(m_time_check);
	opt_row->addStretch();
	outer->addLayout(opt_row);

	return group;
}

QWidget *SpectralMomentsQueryEditor::createContextPanel()
{
	auto *group = new QuerySection(tr("Context"));
	auto *layout = new QHBoxLayout(group->body());
	m_ctx_none = new QRadioButton(tr("No context"));
	m_ctx_labels = new QRadioButton(tr("Surrounding labels"));
	m_ctx_event = new QRadioButton(tr("Within event"));
	m_ctx_event->setToolTip(tr("Text to the left and right of the match inside the matched event only"));
	m_ctx_kwic = new QRadioButton(tr("Number of characters"));
	m_ctx_length = new QSpinBox;
	m_ctx_length->setRange(1, 1000);
	m_ctx_length->setValue(Settings::get_int("concordance", "context_length"));
	layout->addWidget(m_ctx_none);
	layout->addWidget(m_ctx_labels);
	layout->addWidget(m_ctx_event);
	layout->addWidget(m_ctx_kwic);
	layout->addWidget(m_ctx_length);
	layout->addStretch();
	connect(m_ctx_none, &QRadioButton::toggled, this, [this](bool on) {
		if (on) { m_ctx_length->setEnabled(false); }
	});
	connect(m_ctx_labels, &QRadioButton::toggled, this, [this](bool on) {
		if (on) { m_ctx_length->setEnabled(false); }
	});
	connect(m_ctx_kwic, &QRadioButton::toggled, this, [this](bool on) {
		if (on) { m_ctx_length->setEnabled(true); }
	});
	connect(m_ctx_event, &QRadioButton::toggled, this, [this](bool on) {
		if (on) { m_ctx_length->setEnabled(false); }
	});
	query_kit::selectDefaultContext(m_ctx_none, m_ctx_labels, m_ctx_event, m_ctx_kwic);
	return group;
}

QWidget *SpectralMomentsQueryEditor::createFileSelector()
{
	auto *group = new QuerySection(tr("Annotations"));
	auto *layout = new QVBoxLayout(group->body());
	layout->addWidget(query_kit::fieldLabel(tr("Description")));
	auto *desc_row = new QHBoxLayout;
	m_desc_op_combo = new QComboBox;
	m_desc_op_combo->addItem(tr("is exactly"));   m_desc_op_combo->addItem(tr("is not"));
	m_desc_op_combo->addItem(tr("contains"));      m_desc_op_combo->addItem(tr("doesn't contain"));
	m_desc_op_combo->addItem(tr("matches"));       m_desc_op_combo->addItem(tr("doesn't match"));
	m_desc_op_combo->setCurrentIndex(2);
	m_desc_op_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_desc_op_combo->setMinimumContentsLength(9);
	desc_row->addWidget(m_desc_op_combo);
	m_desc_edit = new QLineEdit;
	m_desc_edit->setPlaceholderText(tr("Filter by description..."));
	desc_row->addWidget(m_desc_edit, 1);
	layout->addLayout(desc_row);
	m_file_list = new QListWidget;
	m_file_list->setObjectName(QStringLiteral("queryList"));
	m_file_list->setMaximumHeight(180);
	m_file_list->setToolTip(tr("Check specific files, or leave all unchecked to search all files"));
	for (auto &annot : Project::get()->get_annotations()) {
		auto qlabel = QString::fromUtf8(annot->label().data(), (int)annot->label().size());
		auto *item = new QListWidgetItem(qlabel);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Unchecked);
		item->setData(Qt::UserRole, QString::fromUtf8(annot->path().data(), (int)annot->path().size()));
		item->setToolTip(item->data(Qt::UserRole).toString());
		m_file_list->addItem(item);
	}
	layout->addSpacing(4);
	layout->addWidget(query_kit::fieldLabel(tr("Files (leave all unchecked to search them all)")));
	layout->addWidget(m_file_list);
	return group;
}

QWidget *SpectralMomentsQueryEditor::createMetadataPanel()
{
	return query_kit::makePropertiesSection(m_properties, this, [this]() {
		if (m_save_btn) m_save_btn->setEnabled(true);
		if (m_save_as_btn) m_save_as_btn->setEnabled(true);
	});
}

QWidget *SpectralMomentsQueryEditor::createButtonPanel()
{
	QPushButton *cancel_btn, *ok_btn;
	auto *widget = query_kit::makeFooter(m_save_btn, m_save_as_btn, cancel_btn, ok_btn);
	connect(ok_btn, &QPushButton::clicked, this, &SpectralMomentsQueryEditor::onExecute);
	connect(cancel_btn, &QPushButton::clicked, this, &QDialog::reject);
	connect(m_save_btn, &QPushButton::clicked, this, &SpectralMomentsQueryEditor::onSave);
	connect(m_save_as_btn, &QPushButton::clicked, this, &SpectralMomentsQueryEditor::onSaveAs);
	return widget;
}

void SpectralMomentsQueryEditor::parseQuery()
{
	m_query->clear();
	m_script_section->store(*m_query);
	auto name = m_name_edit->text().trimmed();
	if (name.isEmpty()) name = m_name_edit->placeholderText();
	m_query->set_label(String(name.toUtf8().constData()), false);

	if (!m_desc_edit->text().trimmed().isEmpty()) {
		auto op = static_cast<DescMetaConstraint::Operator>(m_desc_op_combo->currentIndex());
		m_query->add_metaconstraint(std::make_shared<DescMetaConstraint>(op, String(m_desc_edit->text().toUtf8().constData())), false);
	}
	for (auto *pw : m_properties) { auto mc = pw->buildMetaConstraint(); if (mc) m_query->add_metaconstraint(std::move(mc), false); }

	Array<Handle<Annotation>> annotations;
	for (int i = 0; i < m_file_list->count(); i++) {
		if (m_file_list->item(i)->checkState() == Qt::Checked) {
			String path(m_file_list->item(i)->data(Qt::UserRole).toString().toUtf8().constData());
			auto annot = handle_cast<Annotation>(Project::get()->get(path));
			if (annot) annotations.append(std::move(annot));
		}
	}
	m_query->set_selection(std::move(annotations));

	m_query->set_reference_constraint(m_ref_constraint->value());

	// Duration
	m_query->set_include_duration(m_duration_check->isChecked());
	m_query->set_duration_in_ms(m_duration_ms->isChecked());

	if (m_ctx_none->isChecked()) { m_query->set_context(Query::Context::None); }
	else if (m_ctx_labels->isChecked()) {
		m_query->set_context(Query::Context::Labels);
	} else if (m_ctx_kwic->isChecked()) {
		m_query->set_context(Query::Context::KWIC);
		m_query->set_context_length(m_ctx_length->value());
		Settings::set_value("concordance", "context_length", intptr_t(m_ctx_length->value()));
	}
	else if (m_ctx_event->isChecked()) {
		m_query->set_context(Query::Context::WithinEvent);
	}
	for (auto &c : m_constraints->parseConstraints()) m_query->add_constraint(std::move(c), false);

	// ── Analysis parameters ─────────────────────────────────────────────
	bool ok;
	double win_dur = m_window_duration_edit->text().toDouble(&ok);
	if (!ok || win_dur <= 0) throw std::runtime_error("Invalid window duration (must be > 0)");
	m_query->set_window_duration(win_dur);

	// Window type
	QString wt = m_window_type_combo->currentText();
	if (wt == "Hann")              m_query->set_window_type(speech::WindowType::Hann);
	else if (wt == "Gaussian")     m_query->set_window_type(speech::WindowType::Gaussian);
	else if (wt == "Blackman")     m_query->set_window_type(speech::WindowType::Blackman);
	else if (wt == "Bartlett")     m_query->set_window_type(speech::WindowType::Bartlett);
	else if (wt == "Rectangular")  m_query->set_window_type(speech::WindowType::Rectangular);
	else                           m_query->set_window_type(speech::WindowType::Hamming);

	double min_f = m_min_freq_edit->text().toDouble(&ok);
	if (!ok || min_f < 0) throw std::runtime_error("Invalid minimum frequency");
	m_query->set_min_frequency(min_f);

	double max_f = m_max_freq_edit->text().toDouble(&ok);
	if (!ok || max_f < 0) throw std::runtime_error("Invalid maximum frequency");
	m_query->set_max_frequency(max_f);

	m_query->set_use_preemphasis(m_preemph_check->isChecked());
	if (m_preemph_check->isChecked()) {
		double pe = m_preemph_edit->text().toDouble(&ok);
		if (!ok || pe < 0) throw std::runtime_error("Invalid pre-emphasis threshold");
		m_query->set_preemphasis(pe);
	}

	int frames = m_frames_edit->text().toInt(&ok);
	if (!ok || frames < 1) throw std::runtime_error("Invalid number of frames (must be a positive integer)");
	m_query->set_frame_count(frames);
	m_query->set_keep_frames_inside(m_keep_inside_check->isChecked());

	// Output selection (at least one must be checked)
	m_query->set_output_cog(m_cog_check->isChecked());
	m_query->set_output_spread(m_spread_check->isChecked());
	m_query->set_output_skewness(m_skewness_check->isChecked());
	m_query->set_output_kurtosis(m_kurtosis_check->isChecked());
	m_query->set_output_flatness(m_flatness_check->isChecked());
	m_query->set_flatness_linear(m_flatness_scale_combo->currentIndex() == 1);
	if (!m_cog_check->isChecked() && !m_spread_check->isChecked() &&
	    !m_skewness_check->isChecked() && !m_kurtosis_check->isChecked() && !m_flatness_check->isChecked())
	{
		throw std::runtime_error("At least one measure must be selected");
	}

	// Measurement location
	if (m_midpoint_radio->isChecked()) {
		m_query->set_method(SpectralMomentsQuery::Method::Midpoint);
	} else if (m_step_radio->isChecked()) {
		bool step_ok;
		double step_ms = m_step_edit->text().toDouble(&step_ok);
		if (!step_ok || step_ms <= 0) throw std::runtime_error("Invalid measurement step (must be a positive number of milliseconds)");
		m_query->set_method(SpectralMomentsQuery::Method::Step);
		m_query->set_measurement_step(step_ms / 1000.0);
		m_query->set_output_series(true); m_query->set_output_average(false);
		m_query->set_initial_layout(Concordance::Layout::Long);
	} else {
		m_query->set_method(SpectralMomentsQuery::Method::NPoint);
		if (m_long_radio->isChecked()) {
			m_query->set_output_series(true); m_query->set_output_average(false);
			m_query->set_initial_layout(Concordance::Layout::Long);
		} else {
			m_query->set_output_series(true); m_query->set_output_average(m_average_check->isChecked());
			m_query->set_initial_layout(Concordance::Layout::Wide);
		}
		Array<double> points;
		for (auto &s : m_npoint_edit->text().split(' ', Qt::SkipEmptyParts)) {
			double p = s.toDouble(&ok);
			if (!ok || p < 0 || p > 100) throw std::runtime_error("Invalid measurement point (must be between 0 and 100%)");
			points.append(p);
		}
		if (points.empty()) throw std::runtime_error("N-point measurement requires at least one measurement point");
		m_query->set_measurement_points(std::move(points));
	}

	m_query->set_output_time(m_time_check->isChecked());
}

bool SpectralMomentsQueryEditor::validateQuery()
{
	if (!m_script_section->validate(this)) return false;

	if (m_constraints->hasEmptyTarget())
	{
		QMessageBox::warning(this, tr("Invalid query"), tr("Cannot run query with an empty search field."));
		return false;
	}
	return true;
}

void SpectralMomentsQueryEditor::onExecute()
{
	if (!validateQuery()) return;
	try { parseQuery(); }
	catch (std::exception &e) { QMessageBox::warning(this, tr("Invalid settings"), QString::fromUtf8(e.what())); return; }

	QueryProgressDialog progress(*m_query, tr("Measuring spectral shape..."), this);

	try {
		m_concordance = m_query->execute();
		progress.close();
		if (m_query->modified()) Project::updated();
		if (int n = m_query->too_short_count(); n > 0)
		{
			int frames = m_query->frame_count();
			auto ms = QString::number(m_query->window_duration() * 1000, 'g', 4);
			auto what = (frames == 1) ? tr("1 frame of %1 ms").arg(ms) : tr("%1 frames of %2 ms").arg(frames).arg(ms);
			auto span = QString::number(m_query->frame_span() * 1000, 'g', 4);
			QMessageBox::information(this, tr("Spectral shape"),
			        tr("%1 of %2 intervals were too short to compute %3 (they span %4 ms). They were not measured.")
			                .arg(n).arg(m_concordance->match_count()).arg(what).arg(span));
		}
		accept();
	} catch (std::exception &e) {
		progress.close();
		QMessageBox::critical(this, tr("Query error"), QString::fromUtf8(e.what()));
	}
}

void SpectralMomentsQueryEditor::onSave()
{
	if (m_query->path().empty()) { onSaveAs(); return; }
	try { parseQuery(); m_query->save(); }
	catch (std::exception &e) { QMessageBox::warning(this, tr("Save error"), QString::fromUtf8(e.what())); }
}

void SpectralMomentsQueryEditor::onSaveAs()
{
	auto name = m_name_edit->text().trimmed();
	if (name.isEmpty()) name = m_name_edit->placeholderText();
	auto suggested = defaultSaveName(String(name.toUtf8().constData()),
	                                 QStringLiteral(".phon-query"));

	auto path = getSaveFileName(this, tr("Save spectral shape query..."),
		tr("Phonometrica query (*.phon-query)"), suggested);
	if (path.isEmpty()) return;
	bool is_new = m_query->path().empty();
	try {
		parseQuery();
		m_query->set_path(String(path.toUtf8().constData()), true);
		m_query->save();
		if (is_new) { Project::get()->add_query(m_query); Project::updated(); }
	} catch (std::exception &e) { QMessageBox::warning(this, tr("Save error"), QString::fromUtf8(e.what())); }
}

void SpectralMomentsQueryEditor::loadQuery()
{
	m_script_section->load(*m_query);

	auto label = m_query->label();
	if (!label.empty()) m_name_edit->setText(QString::fromUtf8(label.data(), (int)label.size()));

	for (auto &mc : m_query->metaconstraints()) {
		if (auto *desc = dynamic_cast<DescMetaConstraint*>(mc.get())) {
			m_desc_op_combo->setCurrentIndex(static_cast<int>(desc->op));
			m_desc_edit->setText(QString::fromUtf8(desc->value.data(), (int)desc->value.size()));
		} else if (auto *text_mc = dynamic_cast<TextMetaConstraint*>(mc.get())) {
			for (auto *pw : m_properties) if (pw->category() == text_mc->category && pw->type() == typeid(String)) { pw->loadTextValues(text_mc->values); break; }
		} else if (auto *num_mc = dynamic_cast<NumericMetaConstraint*>(mc.get())) {
			for (auto *pw : m_properties) if (pw->category() == num_mc->category && pw->type() == typeid(double)) { pw->loadNumericValue(num_mc->op, num_mc->value); break; }
		} else if (auto *bool_mc = dynamic_cast<BooleanMetaConstraint*>(mc.get())) {
			for (auto *pw : m_properties) if (pw->category() == bool_mc->category && pw->type() == typeid(bool)) { pw->loadBoolean(bool_mc->value); break; }
		}
	}
	for (auto &file : m_query->selection())
		for (int i = 0; i < m_file_list->count(); i++)
			if (String(m_file_list->item(i)->data(Qt::UserRole).toString().toUtf8().constData()) == file->path())
				{ m_file_list->item(i)->setCheckState(Qt::Checked); break; }

	// Constraints
	m_constraints->loadConstraints(*m_query);

	m_ref_constraint->setValue(m_query->reference_constraint());

	// Duration
	m_duration_check->setChecked(m_query->include_duration());
	if (m_query->duration_in_ms()) m_duration_ms->setChecked(true);
	else m_duration_s->setChecked(true);

	switch (m_query->context()) {
		case Query::Context::Labels: m_ctx_labels->setChecked(true); break;
		case Query::Context::KWIC: m_ctx_kwic->setChecked(true); m_ctx_length->setValue(m_query->context_length()); break;
		case Query::Context::WithinEvent: m_ctx_event->setChecked(true); break;
		default: m_ctx_none->setChecked(true); break;
	}

	// Analysis parameters
	m_window_duration_edit->setText(QString::number(m_query->window_duration(), 'f', 4));
	selectWindowType(m_window_type_combo, m_query->window_type());

	m_min_freq_edit->setText(QString::number(m_query->min_frequency(), 'f', 0));
	m_max_freq_edit->setText(QString::number(m_query->max_frequency(), 'f', 0));
	m_preemph_check->setChecked(m_query->use_preemphasis());
	m_preemph_edit->setText(QString::number(m_query->preemphasis(), 'f', 0));
	m_preemph_edit->setEnabled(m_query->use_preemphasis());
	m_frames_edit->setText(QString::number(m_query->frame_count()));
	m_keep_inside_check->setChecked(m_query->keep_frames_inside());

	// Output selection
	m_cog_check->setChecked(m_query->output_cog());
	m_spread_check->setChecked(m_query->output_spread());
	m_skewness_check->setChecked(m_query->output_skewness());
	m_kurtosis_check->setChecked(m_query->output_kurtosis());
	m_flatness_check->setChecked(m_query->output_flatness());
	m_flatness_scale_combo->setCurrentIndex(m_query->flatness_linear() ? 1 : 0);
	m_flatness_scale_combo->setEnabled(m_query->output_flatness());

	if (m_query->method() == SpectralMomentsQuery::Method::NPoint) {
		m_npoint_radio->setChecked(true);
		QString pts;
		for (intptr_t i = 0; i < m_query->measurement_points().size(); i++) {
			if (i > 0) pts += ' ';
			pts += QString::number(m_query->measurement_points()[i]);
		}
		m_npoint_edit->setText(pts);
		if (m_query->initial_layout() == Concordance::Layout::Long) m_long_radio->setChecked(true);
		else { m_wide_radio->setChecked(true); m_average_check->setChecked(m_query->output_average()); }
	} else if (m_query->method() == SpectralMomentsQuery::Method::Step) {
		m_step_edit->setText(QString::number(m_query->measurement_step() * 1000.0));
		m_step_radio->setChecked(true);
	} else {
		m_midpoint_radio->setChecked(true);
	}

	m_time_check->setChecked(m_query->output_time());
}

} // namespace phonometrica
