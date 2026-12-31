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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The Explore tab of the analysis view: the choices of the tab, read and set as an ExploreSpec, its columns  *
 * calculated from the current model, the Customize dialog and the summary table. The plots are drawn by               *
 * ExplorePlotter (explore_plot.hpp). See analysis_view.hpp.                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleValidator>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QVBoxLayout>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/analysis_view_internal.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/plot_references_editor.hpp>

namespace phonometrica {

// =====================================================================
// EDA
// =====================================================================

void AnalysisView::onEdaPlotTypeChanged()
{
	// Read the new selection from the combo's userData (set via addItem with
	// (int)EdaPlotType::*). Falling back to Auto on any unexpected value
	// keeps the function robust to combo reorderings.
	auto data = m_eda_plot_type_combo->currentData();
	auto new_type = data.isValid() ? static_cast<EdaPlotType>(data.toInt())
	                                : EdaPlotType::Auto;

	// Apply defaults only when the type genuinely changes — otherwise every
	// updateEdaPlot would clobber per-session user toggles.
	if (new_type != m_last_eda_plot_type)
	{
		// Reset every variable slot to (None) so the user starts fresh.
		// Without this, switching from a grouped Scatter to a Histogram
		// silently inherits the prior Group selection, producing an
		// unexpected overlay; the user's complaint was exactly this.
		// blockSignals prevents an avalanche of onEdaChanged from each
		// individual combo reset — updateEdaPlot will fire once at the end
		// via onEdaChanged.
		auto reset = [](QComboBox *c) {
			if (!c) return;
			c->blockSignals(true);
			c->setCurrentIndex(0);
			c->blockSignals(false);
		};
		reset(m_eda_x_combo);
		reset(m_eda_y_combo);
		reset(m_eda_group_combo);
		reset(m_eda_pool_combo);
		reset(m_eda_style_combo);
		reset(m_eda_label_combo);
		reset(m_eda_path_combo);
		reset(m_eda_color_combo);
		reset(m_eda_cells_combo);
		reset(m_eda_value_combo);
		reset(m_eda_facet_combo);
		reset(m_eda_facet_rows_combo);
		reset(m_eda_axes_combo);
		reset(m_eda_x_scale_combo);
		reset(m_eda_y_scale_combo);
		m_eda_x_scale = m_eda_y_scale = AxisScale::Linear;
		setMeasurements({});
		{
			QSignalBlocker blocker(m_eda_same_panel_check);
			m_eda_same_panel_check->setChecked(false);
		}
		reset(m_eda_series_combo);
		reset(m_eda_z_combo);

		// Drop any user customizations — the title/labels/ranges were tied
		// to the previous plot and no longer fit. The user can re-open the
		// dialog after picking new variables.
		m_eda_customization.clear();
		setEdaHint(QString());

		applyEdaPlotTypeDefaults(new_type);
		m_last_eda_plot_type = new_type;
	}
	onEdaChanged();
}

void AnalysisView::applyEdaPlotTypeDefaults(EdaPlotType type)
{
	// Block signals on the checkboxes we're touching so the cascade of
	// `toggled` signals doesn't trigger updateEdaPlot mid-update — we want
	// onEdaChanged to fire once at the end (in onEdaPlotTypeChanged).
	auto guard = [](QCheckBox *c, bool checked) {
		c->blockSignals(true);
		c->setChecked(checked);
		c->blockSignals(false);
	};

	auto set_align = [this](eda::TimeAlignment alignment) {
		QSignalBlocker blocker(m_eda_align_combo);
		m_eda_align_combo->setCurrentIndex(m_eda_align_combo->findData((int) alignment));
	};

	// Slot labels reflect the chart's variable conventions. Formant chart
	// renames "X:" / "Y:" to "F2:" / "F1:" to match phonetic practice; every
	// other type uses the neutral labels. Always reset back to X/Y when
	// leaving Formant chart so the labels don't get stuck.
	if (m_eda_x_slot_label) {
		m_eda_x_slot_label->setText(type == EdaPlotType::Trajectory ? tr("Time") : tr("X"));
	}
	if (m_eda_y_slot_label) {
		m_eda_y_slot_label->setText(tr("Y"));
	}
	// Formant chart: slots named after the formants of the pair, filled with the F1/F2/F3 columns if there are any.
	if (type == EdaPlotType::FormantChart)
		applyFormantPair(true);

	// The points of scatter plots and formant charts, without contours.
	guard(m_eda_contour_check, false);
	guard(m_eda_show_points_check, true);
	m_eda_contour_levels = ExploreSpec().contour_levels;

	switch (type)
	{
	case EdaPlotType::FormantChart:
		// FormantChart's identity is reversed axes (handled inside
		// updateEdaPlot via is_formant_chart), not extra overlays.
		// Raw formant clouds are useful too — leave Mean and Ellipse OFF
		// by default so the user opts in. Same for the other overlays.
		guard(m_eda_mean_check, false);
		guard(m_eda_ellipse_check, false);
		guard(m_eda_formant_check, false);
		guard(m_eda_regline_check, false);
		if (m_eda_ellipse_spin) m_eda_ellipse_spin->setValue(95);
		// Paths (Path by): tokens of different durations are compared at the same proportions of their duration, and
		// their tracks are not drawn.
		guard(m_eda_tracks_check, false);
		set_align(eda::TimeAlignment::Normalized);
		break;
	case EdaPlotType::Scatter:
		// Fresh scatter: all overlays off so the user opts in.
		guard(m_eda_loess_check, false);
		guard(m_eda_mean_check, false);
		guard(m_eda_ellipse_check, false);
		guard(m_eda_formant_check, false);
		guard(m_eda_regline_check, false);
		break;
	case EdaPlotType::BoxPlot:
		// The mean diamond is opt-in.
		guard(m_eda_mean_check, false);
		guard(m_eda_regline_check, false);
		break;
	case EdaPlotType::Histogram:
		// A fresh histogram shows its bars.
		m_eda_hist_show_combo->blockSignals(true);
		m_eda_hist_show_combo->setCurrentIndex(0);
		m_eda_hist_show_combo->blockSignals(false);
		guard(m_eda_regline_check, false);
		break;
	case EdaPlotType::BarChart:
		guard(m_eda_regline_check, false);
		break;
	case EdaPlotType::Heatmap:
		// Heatmap is a 2-D contingency table — no overlays apply. Group /
		// Facet are not used (the two categorical axes already saturate
		// the visual dimensions); they're hidden by updateEdaPlot's
		// visibility logic, but turning off any leftover toggles keeps
		// the customize state clean.
		guard(m_eda_regline_check, false);
		guard(m_eda_mean_check, false);
		guard(m_eda_ellipse_check, false);
		guard(m_eda_formant_check, false);
		break;
	case EdaPlotType::Means:
		// Means of Y per X level with error bars, one line per Group level
		// (interaction plot), and one per level of Pool by if there is one.
		// Other overlays don't apply.
		guard(m_eda_tracks_check, true);
		guard(m_eda_regline_check, false);
		guard(m_eda_mean_check, false);
		guard(m_eda_ellipse_check, false);
		guard(m_eda_formant_check, false);
		break;
	case EdaPlotType::Proportion:
		// Proportion plot computes mean(Y) per X level with Wilson CIs.
		// Optional Group splits each X level into one curve per Group
		// level. With Pool by, the proportions of its levels are drawn too.
		// The logistic curve of a numeric X is opt-in, and the bins of
		// another plot do not apply.
		guard(m_eda_logistic_check, false);
		{
			QSignalBlocker blocker(m_bins_spin);
			m_bins_spin->setValue(0);
		}
		// Other overlays don't apply.
		guard(m_eda_tracks_check, true);
		guard(m_eda_regline_check, false);
		guard(m_eda_mean_check, false);
		guard(m_eda_ellipse_check, false);
		guard(m_eda_formant_check, false);
		break;
	case EdaPlotType::Trajectory:
		// Tracks and their mean are both on: the tracks show the spread and
		// spot bad measurements, the mean the overall shape. The time axis
		// defaults to the normalized time of a concordance in long layout.
		guard(m_eda_regline_check, false);
		guard(m_eda_mean_check, false);
		guard(m_eda_ellipse_check, false);
		guard(m_eda_formant_check, false);
		guard(m_eda_tracks_check, true);
		set_align(eda::TimeAlignment::AsIs);
		if (m_eda_x_combo && m_eda_x_combo->currentIndex() <= 0)
		{
			int i = m_eda_x_combo->findText(QStringLiteral("Time (normalized)"));
			if (i > 0)
			{
				m_eda_x_combo->blockSignals(true);
				m_eda_x_combo->setCurrentIndex(i);
				m_eda_x_combo->blockSignals(false);
			}
		}
		break;
	case EdaPlotType::Auto:
		// Auto preserves whatever state the user had: the existing
		// inference takes over and we don't second-guess their toggles.
		break;
	}
}

void AnalysisView::onEdaGroupChanged()
{
	if (m_eda_group_combo->currentIndex() > 0 && m_eda_color_combo->currentIndex() > 0)
	{
		QSignalBlocker blocker(m_eda_color_combo);
		m_eda_color_combo->setCurrentIndex(0);
	}
	onEdaChanged();
}

void AnalysisView::onEdaColorChanged()
{
	if (sender() == m_eda_color_combo && m_eda_color_combo->currentIndex() > 0)
	{
		QSignalBlocker blocker(m_eda_group_combo);
		m_eda_group_combo->setCurrentIndex(0);
	}
	// The limits of the scale were those of another quantity.
	m_eda_customization.color_min.reset();
	m_eda_customization.color_max.reset();
	onEdaChanged();
}

void AnalysisView::onEdaScaleChanged()
{
	// The limits stay at the same place on the axis.
	auto convert = [](auto &lo, auto &hi, AxisScale from, AxisScale to) {
		auto unit = [](AxisScale scale) { return scale == AxisScale::Semitones ? scale : AxisScale::Linear; };
		lo = toAxisScale(unit(to), fromAxisScale(unit(from), lo));
		hi = toAxisScale(unit(to), fromAxisScale(unit(from), hi));
		return std::isfinite(lo) && std::isfinite(hi);
	};
	auto move = [&](double &value, AxisScale from, AxisScale to) {
		double same = value;
		return convert(value, same, from, to);
	};
	auto change = [&](QComboBox *combo, AxisScale &scale, std::optional<double> &lo, std::optional<double> &hi, auto *ranges,
	                  std::vector<ReferenceLine> &lines, double PlotNote::*position) {
		const auto now = static_cast<AxisScale>(combo->currentData().toInt());
		if (now == scale) return;
		if (lo && hi && !convert(*lo, *hi, scale, now))
		{
			lo.reset();
			hi.reset();
		}
		if (ranges) ranges->removeIf([&](auto it) { return !convert(it->first, it->second, scale, now); });
		std::erase_if(lines, [&](ReferenceLine &line) { return !move(line.value, scale, now); });
		std::erase_if(m_eda_customization.references.notes, [&](PlotNote &note) { return !move(note.*position, scale, now); });
		scale = now;
	};
	auto &custom = m_eda_customization;
	change(m_eda_x_scale_combo, m_eda_x_scale, custom.x_min, custom.x_max, static_cast<decltype(&custom.y_ranges)>(nullptr),
	       custom.references.vertical, &PlotNote::x);
	change(m_eda_y_scale_combo, m_eda_y_scale, custom.y_min, custom.y_max, &custom.y_ranges,
	       custom.references.horizontal, &PlotNote::y);
	onEdaChanged();
}

void AnalysisView::setMeasurements(const QStringList &names)
{
	m_eda_more_y_count = std::min(size_t(names.size()), m_eda_more_y.size());
	for (size_t i = 0; i < m_eda_more_y.size(); i++)
	{
		auto *combo = m_eda_more_y[i].combo;
		QSignalBlocker blocker(combo);
		const QString name = names.value(int(i));
		combo->setCurrentIndex(name.isEmpty() ? 0 : std::max(combo->findText(name), 0));
	}
}

void AnalysisView::removeMeasurement(size_t i)
{
	QStringList names;
	for (size_t k = 0; k < m_eda_more_y_count; k++)
		if (k != i) names << (m_eda_more_y[k].combo->currentIndex() > 0 ? m_eda_more_y[k].combo->currentText() : QString());
	setMeasurements(names);
	onEdaChanged();
}

void AnalysisView::onEdaChanged()
{
	updateEdaPlot();
	updateEdaSummary();
	updateDetachActionsEnabled();
}

void AnalysisView::setEdaHint(const QString &msg)
{
	// The hint label lives between the plot widget and the controls strip
	// (see setupUi). Hidden when empty so the layout doesn't reserve dead
	// vertical space when nothing's wrong.
	if (!m_eda_hint_label) return;
	if (msg.isEmpty()) {
		m_eda_hint_label->clear();
		m_eda_hint_label->setVisible(false);
	} else {
		m_eda_hint_label->setText(msg);
		m_eda_hint_label->setVisible(true);
	}
}

void AnalysisView::onCustomizeEda()
{
	// Opens a modal dialog. Pre-fills from the
	// current m_eda_customization so the user sees their last settings.
	// On Accept, copy field values back into m_eda_customization and
	// trigger a re-render. On Reset, clear customization in-place.
	// Cancel discards the form edits.

	QDialog dlg(this);
	dlg.setWindowTitle(tr("Customize plot"));
	dlg.setMinimumWidth(360);

	auto *form = new QFormLayout;
	form->setLabelAlignment(Qt::AlignRight);

	auto *title_edit = new QLineEdit(m_eda_customization.title);
	title_edit->setPlaceholderText(tr("(use auto-generated title)"));
	form->addRow(tr("Title:"), title_edit);

	auto *xlabel_edit = new QLineEdit(m_eda_customization.x_label);
	xlabel_edit->setPlaceholderText(tr("(use variable name)"));
	form->addRow(tr("X label:"), xlabel_edit);

	auto *ylabel_edit = new QLineEdit(m_eda_customization.y_label);
	ylabel_edit->setPlaceholderText(tr("(use variable name)"));
	form->addRow(tr("Y label:"), ylabel_edit);

	// Axis range fields. Empty = auto-fit. A locale-tolerant validator
	// accepts dot/comma decimal separators without locking the user out
	// while they're still typing (Intermediate is treated as acceptable).
	auto make_range_field = [](const std::optional<double> &v) {
		auto *e = new QLineEdit;
		e->setPlaceholderText(tr("required"));
		auto *val = new QDoubleValidator(e);
		val->setNotation(QDoubleValidator::StandardNotation);
		e->setValidator(val);
		if (v.has_value()) e->setText(QString::number(*v));
		return e;
	};
	// X/Y range live on one row each as min/max pairs so the dialog stays
	// compact. Layout: [min] – [max].
	auto make_range_row = [](QLineEdit *lo, QLineEdit *hi) {
		auto *w = new QWidget;
		auto *l = new QHBoxLayout(w);
		l->setContentsMargins(0, 0, 0, 0);
		l->addWidget(lo);
		l->addWidget(new QLabel(QStringLiteral(" \u2013 ")));
		l->addWidget(hi);
		return w;
	};

	// A check box in the label slot of the form enables the limits of an axis or of the color scale. Unchecked: the limits
	// are those of the data. Checked: both are required.
	struct RangeRow
	{
		QCheckBox *check;
		QLineEdit *lo, *hi;
		QString title;       // of the message about invalid limits
		bool positive;       // logarithmic axis
	};
	std::vector<RangeRow> ranges;
	auto add_range = [&](const QString &name, const QString &unit, const std::optional<double> &lo, const std::optional<double> &hi,
	                     bool positive) {
		const bool on = lo.has_value() && hi.has_value();
		RangeRow row{ new QCheckBox(unit.isEmpty() ? name + QLatin1Char(':') : QStringLiteral("%1 (%2):").arg(name, unit)),
		              make_range_field(lo), make_range_field(hi), name, positive };
		row.check->setChecked(on);
		row.lo->setEnabled(on);
		row.hi->setEnabled(on);
		connect(row.check, &QCheckBox::toggled, &dlg, [row](bool checked) {
			row.lo->setEnabled(checked);
			row.hi->setEnabled(checked);
			if (checked) row.lo->setFocus();
		});
		auto *fields = make_range_row(row.lo, row.hi);
		form->addRow(row.check, fields);
		ranges.push_back(row);
		return fields;
	};
	const ExploreSpec spec = exploreSpec();
	const auto &custom = m_eda_customization;
	auto unit = [&](AxisScale scale) { return scale == AxisScale::Semitones ? tr("semitones") : QString(); };
	add_range(tr("Custom X range"), unit(spec.x_scale), custom.x_min, custom.x_max, spec.x_scale == AxisScale::Log);
	// With several measurements in rows of panels, each has its own Y axis.
	const QStringList measurements = (spec.more_y.isEmpty() || spec.same_panel) ? QStringList() : ExplorePlotter::measurements(spec);
	auto *yrange_row = add_range(tr("Custom Y range"), unit(spec.y_scale), custom.y_min, custom.y_max, spec.y_scale == AxisScale::Log);
	const bool numeric_y = measurements.isEmpty() && !ExplorePlotter::isRidges(spec, m_analysis->has_source() ? m_analysis->data() : nullptr);
	form->setRowVisible(yrange_row, numeric_y);
	if (!numeric_y) ranges.back().check->setChecked(false);
	for (auto &name : measurements)
	{
		const auto it = custom.y_ranges.find(name);
		const bool set = it != custom.y_ranges.end();
		add_range(tr("Custom range of %1").arg(name), unit(spec.y_scale), set ? std::optional(it->first) : std::nullopt,
		          set ? std::optional(it->second) : std::nullopt, spec.y_scale == AxisScale::Log);
	}
	// The limits of the color scale, if the plot has one.
	auto *crange_row = add_range(tr("Custom color range"), QString(), custom.color_min, custom.color_max, false);
	ranges.back().check->setToolTip(tr("The limits of the color scale. The values beyond them have the color of the nearest limit."));
	form->setRowVisible(crange_row, m_eda_color_limits);

	// Facet columns spinbox. 0 means auto.
	auto *facet_ncols_spin = new QSpinBox;
	facet_ncols_spin->setRange(0, 8);
	facet_ncols_spin->setSpecialValueText(tr("auto"));
	facet_ncols_spin->setValue(m_eda_customization.facet_ncols);
	facet_ncols_spin->setToolTip(tr("Columns per row in faceted layouts. "
	                                 "0 = auto (capped at 4 for readability)."));
	form->addRow(tr("Facet columns:"), facet_ncols_spin);
	form->setRowVisible(facet_ncols_spin, m_eda_facet_ncols);

	// The text of the plots, in the three tabs.
	auto *font_check = new QCheckBox(tr("Custom font:"));
	auto *font_combo = new QFontComboBox;
	const QString style_tip = tr("The font and the text size are those of all the plots of the analysis (Explore, Effects and Diagnostics).");
	font_check->setToolTip(style_tip);
	font_check->setChecked(!m_plot_font.isEmpty());
	font_combo->setCurrentFont(m_plot_font.isEmpty() ? QApplication::font() : QFont(m_plot_font));
	font_combo->setEnabled(font_check->isChecked());
	connect(font_check, &QCheckBox::toggled, font_combo, &QWidget::setEnabled);
	form->addRow(font_check, font_combo);
	const double default_size = 11;
	auto *font_size_spin = new QDoubleSpinBox;
	font_size_spin->setRange(4, 36);
	font_size_spin->setDecimals(1);
	font_size_spin->setSingleStep(0.5);
	font_size_spin->setSuffix(tr(" pt"));
	font_size_spin->setValue(m_plot_font_size > 0 ? m_plot_font_size : default_size);
	font_size_spin->setToolTip(tr("The size of the text of the axes. The margins, the legend and the points follow it.") + QLatin1Char(' ') + style_tip);
	form->addRow(tr("Text size:"), font_size_spin);

	// The lines and notes that the axes of the plot can show.
	const auto [numeric_x, numeric_y_axis] = m_eda_plot->numericAxes();
	auto *references = new PlotReferencesEditor(numeric_x, numeric_y_axis, spec.x_scale == AxisScale::Log, spec.y_scale == AxisScale::Log);
	references->setReferences(custom.references);
	form->addRow(tr("Lines and notes:"), references);
	form->setRowVisible(references, numeric_x || numeric_y_axis);

	// Buttons: Reset, then standard Cancel/OK.
	auto *bbox = new QDialogButtonBox(
	    QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset);
	// Validate ranges before accepting: when a "Custom range" box is
	// checked, both min and max must parse to finite numbers. If not,
	// warn and keep the dialog open so the user can fix the field. We
	// route accepted -> our lambda (instead of QDialog::accept directly)
	// so we control the gate.
	auto parse_range_field = [](QLineEdit *e) -> std::optional<double> {
		QString s = e->text().trimmed();
		if (s.isEmpty()) return std::nullopt;
		// Tolerate comma decimals from FR locales.
		s.replace(',', '.');
		bool ok = false;
		double d = s.toDouble(&ok);
		if (!ok || !std::isfinite(d)) return std::nullopt;
		return d;
	};
	auto try_accept = [&]() {
		for (auto &range : ranges)
		{
			if (!range.check->isChecked()) continue;
			const auto lo = parse_range_field(range.lo), hi = parse_range_field(range.hi);
			if (!lo || !hi || *lo == *hi)
			{
				QMessageBox::warning(&dlg, range.title, tr("This range needs two different numbers. Uncheck \u201c%1\u201d to use the "
				                                           "automatic range instead.").arg(range.title));
				return;
			}
			if (range.positive && (*lo <= 0 || *hi <= 0))
			{
				QMessageBox::warning(&dlg, range.title, tr("The limits of a logarithmic axis must be greater than zero."));
				return;
			}
		}
		if (const QString error = references->error(); !error.isEmpty())
		{
			QMessageBox::warning(&dlg, tr("Lines and notes"), error);
			return;
		}
		dlg.accept();
	};
	connect(bbox, &QDialogButtonBox::accepted, &dlg, try_accept);
	connect(bbox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	connect(bbox->button(QDialogButtonBox::Reset), &QPushButton::clicked,
	        &dlg, [&]() {
		// Reset clears the form fields and (on Accept) the customization.
		// Unchecking the range boxes also disables the now-empty min/max
		// fields, giving consistent visual state.
		title_edit->clear();
		xlabel_edit->clear();
		ylabel_edit->clear();
		for (auto &range : ranges)
		{
			range.lo->clear();
			range.hi->clear();
			range.check->setChecked(false);
		}
		facet_ncols_spin->setValue(0);
		font_check->setChecked(false);
		font_size_spin->setValue(default_size);
		references->setReferences({});
	});

	auto *dlg_layout = new QVBoxLayout(&dlg);
	dlg_layout->addLayout(form);
	dlg_layout->addWidget(bbox);

	if (dlg.exec() != QDialog::Accepted) return;

	// Parse field values into the customization struct. A blank field is
	// "use auto"; a value that fails to parse is treated as blank rather
	// than producing a user-hostile error.
	m_eda_customization.title    = title_edit->text().trimmed();
	m_eda_customization.x_label  = xlabel_edit->text().trimmed();
	m_eda_customization.y_label  = ylabel_edit->text().trimmed();
	// The limits in the order of the rows, and in increasing order: X, Y, the measurements and the color scale.
	auto read_range = [&](const RangeRow &range, std::optional<double> &lo, std::optional<double> &hi) {
		lo.reset();
		hi.reset();
		if (!range.check->isChecked()) return;
		lo = parse_range_field(range.lo);
		hi = parse_range_field(range.hi);
		if (lo && hi && *lo > *hi) std::swap(lo, hi);
	};
	read_range(ranges[0], m_eda_customization.x_min, m_eda_customization.x_max);
	read_range(ranges[1], m_eda_customization.y_min, m_eda_customization.y_max);
	m_eda_customization.y_ranges.clear();
	for (int i = 0; i < measurements.size(); i++)
	{
		std::optional<double> lo, hi;
		read_range(ranges[size_t(2 + i)], lo, hi);
		if (lo && hi) m_eda_customization.y_ranges[measurements[i]] = { *lo, *hi };
	}
	read_range(ranges.back(), m_eda_customization.color_min, m_eda_customization.color_max);
	m_eda_customization.facet_ncols = facet_ncols_spin->value();
	m_eda_customization.references = references->references();
	setPlotTextStyle(font_check->isChecked() ? font_combo->currentFont().family() : QString(),
	                 font_size_spin->value() == default_size ? 0 : font_size_spin->value());

	// Re-render with new customization applied.
	updateEdaPlot();
}

void AnalysisView::onRefreshEdaPlot()
{
	// updateEdaPlot() reads cells fresh from m_analysis->data()->get_cell()
	// on every call, so simply re-running it picks up any edits the user
	// made to the source dataset since the last render. No invalidation
	// needed: the DataTable is the single source of truth.
	updateEdaPlot();
}

QString AnalysisView::edaSummaryToText(QChar sep, bool csv_quote) const
{
	int nrows = m_eda_summary->rowCount();
	int ncols = m_eda_summary->columnCount();
	if (nrows == 0 || ncols == 0) return QString();

	auto quote = [&](const QString &s) -> QString {
		if (!csv_quote) return s;
		bool need = s.contains(sep) || s.contains(QLatin1Char('"'))
		         || s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r'));
		if (!need) return s;
		QString out = s;
		out.replace(QStringLiteral("\""), QStringLiteral("\"\""));
		return QLatin1Char('"') + out + QLatin1Char('"');
	};

	QString text;
	// Header row.
	for (int c = 0; c < ncols; c++) {
		if (c > 0) text += sep;
		auto *hdr = m_eda_summary->horizontalHeaderItem(c);
		text += quote(hdr ? hdr->text() : QString());
	}
	text += QLatin1Char('\n');

	// Data rows.
	for (int r = 0; r < nrows; r++) {
		for (int c = 0; c < ncols; c++) {
			if (c > 0) text += sep;
			auto *item = m_eda_summary->item(r, c);
			text += quote(item ? item->text() : QString());
		}
		text += QLatin1Char('\n');
	}
	return text;
}

void AnalysisView::onCopyEdaSummary()
{
	QString text = edaSummaryToText(QLatin1Char('\t'), /*csv_quote=*/false);
	if (text.isEmpty()) return;
	QApplication::clipboard()->setText(text);

	auto *main_win = qobject_cast<QMainWindow *>(window());
	if (main_win && main_win->statusBar()) {
		main_win->statusBar()->showMessage(tr("Summary copied to clipboard"), 2000);
	}
}

void AnalysisView::onSaveEdaSummary(TableFormat format)
{
	if (m_eda_summary->rowCount() == 0 || m_eda_summary->columnCount() == 0) {
		QMessageBox::information(this, tr("Save summary"),
		                          tr("The summary table is empty."));
		return;
	}
	QString path = getSaveTableName(this, tr("Save summary"), QStringLiteral("summary"), true, QString(), format);
	if (path.isEmpty()) return;

	if (isXlsxPath(path))
	{
		String file(path.toUtf8().constData());
		try
		{
			summaryDataset(m_eda_summary_data)->to_xlsx(file, String("Summary"));
		}
		catch (std::exception &e)
		{
			QMessageBox::critical(this, tr("Save summary"), QString::fromUtf8(e.what()));
			return;
		}
		MainWindow::addExportedFile(this, QString(), file);
		return;
	}

	const bool tabs = path.endsWith(QLatin1String(".tsv"), Qt::CaseInsensitive);
	QString text = edaSummaryToText(tabs ? QLatin1Char('\t') : QLatin1Char(','), /*csv_quote=*/true);
	saveTextFile(this, tr("Save summary"), path, text.toUtf8());
}

void AnalysisView::onEdaSummaryContextMenu(const QPoint &pos)
{
	if (m_eda_summary->rowCount() == 0 || m_eda_summary->columnCount() == 0)
		return;

	QMenu menu(m_eda_summary);
	auto *copy_action = menu.addAction(tr("Copy"));
	auto *save_action = menu.addAction(tr("Save as..."));

	QAction *chosen = menu.exec(m_eda_summary->viewport()->mapToGlobal(pos));
	if (chosen == copy_action) onCopyEdaSummary();
	else if (chosen == save_action) onSaveEdaSummary(TableFormat::Default);
}

void AnalysisView::fitEdaControls()
{
	if (!m_eda_controls_scroll || !m_eda_controls_scroll->widget())
		return;
	// As tall as the choices once wrapped to the strip's width.
	QWidget *content = m_eda_controls_scroll->widget();
	int width = m_eda_controls_scroll->viewport()->width();
	int height = content->hasHeightForWidth() ? content->heightForWidth(width) : content->sizeHint().height();
	if (height <= 0) height = content->sizeHint().height();
	if (m_eda_controls_scroll->height() != height)
		m_eda_controls_scroll->setFixedHeight(height);
}

bool AnalysisView::isColumnNumeric(const String &col_name) const
{
	// Virtual model columns are always numeric.
	if (isVirtualEdaColumn(QString::fromUtf8(col_name.data(), (int) col_name.size()))) return true;
	return m_analysis->has_source() && ExplorePlotter::columnIsNumeric(m_analysis->data(), col_name);
}


AnalysisView::EdaPlotType AnalysisView::currentEdaPlotType() const
{
	auto data = m_eda_plot_type_combo->currentData();
	return data.isValid() ? static_cast<EdaPlotType>(data.toInt()) : EdaPlotType::Auto;
}




FormantPair AnalysisView::edaFormantPair() const
{
	return static_cast<FormantPair>(m_eda_formant_pair_combo->currentData().toInt());
}

void AnalysisView::applyFormantPair(bool select_columns)
{
	// X across, Y up: F2 × F1 (the vowel chart), F2 × F3, or F2 × F1 with F3 in depth.
	auto pair = edaFormantPair();
	QString x = QStringLiteral("F2");
	QString y = (pair == FormantPair::F2F3) ? QStringLiteral("F3") : QStringLiteral("F1");
	m_eda_x_slot_label->setText(x);
	m_eda_y_slot_label->setText(y);
	m_eda_z_slot_label->setText(QStringLiteral("F3"));
	if (!select_columns) return;

	// Columns named exactly F1, F2, F3 (as in formant concordances) fill the slots.
	auto pick = [](QComboBox *combo, const QString &name) {
		int i = combo->findText(name);
		if (i <= 0) return;
		combo->blockSignals(true);
		combo->setCurrentIndex(i);
		combo->blockSignals(false);
	};
	pick(m_eda_x_combo, x);
	pick(m_eda_y_combo, y);
	if (pair == FormantPair::F1F2F3)
		pick(m_eda_z_combo, QStringLiteral("F3"));
}


// =====================================================================
// EDA virtual model columns
// =====================================================================

bool AnalysisView::isVirtualEdaColumn(const QString &name)
{
	return ExplorePlotter::isVirtualColumn(name);
}

Array<String> AnalysisView::buildVirtualEdaCells(const QString &name)
{
	// Early-out cases: no model, no source, or unknown virtual name.
	if (m_current_model < 0 || m_current_model >= m_analysis->model_count())
		return Array<String>();
	if (!m_analysis->has_source())
		return Array<String>();
	if (!isVirtualEdaColumn(name))
		return Array<String>();

	auto &m = m_analysis->model(m_current_model);
	if (!m.has_source_rows())
		return Array<String>();

	intptr_t nr = m_analysis->data()->row_count();

	// Resolve the source array of per-observation values for this virtual name.
	Array<double> aligned;
	if (name == QStringLiteral("(fitted)"))
	{
		if (m.fitted.empty()) return Array<String>();
		aligned = m.fitted_aligned(nr);
	}
	else if (name == QStringLiteral("(residuals)"))
	{
		if (m.residuals.empty()) return Array<String>();
		aligned = m.residuals_aligned(nr);
	}
	else // (scaled residuals)
	{
		auto *sr = ensureScaledResiduals(m);
		if (!sr || sr->residuals.empty()) return Array<String>();
		aligned = m.align_to_source(sr->residuals, nr);
	}

	if (aligned.empty()) return Array<String>();

	// Format each aligned value as a String, using "nan" for NaN entries so
	// downstream to_float / empty-cell checks treat excluded rows as missing,
	// matching the convention at fitting.cpp:145.
	Array<String> cells(nr, String());
	for (intptr_t r = 0; r < nr; r++)
	{
		double v = aligned[r];
		if (std::isnan(v))
			cells[r] = String("nan");
		else
			cells[r] = String::format("%.17g", v);
	}
	return cells;
}

void AnalysisView::refreshEdaVirtualColumns()
{
	// Remember the current text selection so we can preserve it if still valid.
	QString x_selected = m_eda_x_combo->currentText();
	QString y_selected = m_eda_y_combo->currentText();

	// Strip any existing virtual entries and their separator. Real columns
	// plus the leading "(None)" stay; virtual entries always sit at the end.
	auto strip_virtuals = [](QComboBox *combo) {
		for (int i = combo->count() - 1; i >= 0; i--)
		{
			QString t = combo->itemText(i);
			if (t.isEmpty() || isVirtualEdaColumn(t)) {
				combo->removeItem(i);
			}
		}
	};

	// We need to block signals on the combos during restructuring, otherwise
	// removeItem() / addItem() will fire currentIndexChanged mid-rebuild and
	// re-enter updateEdaPlot with inconsistent state.
	QSignalBlocker bx(m_eda_x_combo);
	QSignalBlocker by(m_eda_y_combo);

	strip_virtuals(m_eda_x_combo);
	strip_virtuals(m_eda_y_combo);

	// Only add virtual entries if there's a current model with aligned data.
	bool offer_virtuals = false;
	if (m_current_model >= 0 && m_current_model < m_analysis->model_count()
	    && m_analysis->has_source())
	{
		auto &m = m_analysis->model(m_current_model);
		offer_virtuals = m.has_source_rows() && !m.fitted.empty();
	}

	if (offer_virtuals)
	{
		auto add_virtual_block = [](QComboBox *combo) {
			combo->insertSeparator(combo->count());
			combo->addItem(QStringLiteral("(fitted)"));
			combo->addItem(QStringLiteral("(residuals)"));
			combo->addItem(QStringLiteral("(scaled residuals)"));
		};
		add_virtual_block(m_eda_x_combo);
		add_virtual_block(m_eda_y_combo);
	}

	// Restore previous selection if still present; otherwise fall back to
	// index 0 ("(None)").
	auto restore = [](QComboBox *combo, const QString &sel) {
		int idx = combo->findText(sel);
		combo->setCurrentIndex(idx >= 0 ? idx : 0);
	};
	restore(m_eda_x_combo, x_selected);
	restore(m_eda_y_combo, y_selected);
}

// =====================================================================
// Explore tab: the choices of the tab as an ExploreSpec, drawn by ExplorePlotter
// =====================================================================

ExploreSpec AnalysisView::exploreSpec() const
{
	ExploreSpec spec;
	spec.type = currentEdaPlotType();
	auto slot = [](const QComboBox *combo) { return (combo->currentIndex() > 0) ? combo->currentText() : QString(); };
	spec.x = slot(m_eda_x_combo);
	spec.y = slot(m_eda_y_combo);
	spec.z = slot(m_eda_z_combo);
	spec.group = slot(m_eda_group_combo);
	spec.facet = slot(m_eda_facet_combo);
	spec.facet_rows = slot(m_eda_facet_rows_combo);
	spec.free_x = m_eda_axes_combo->currentData().toInt() & 1;
	spec.free_y = m_eda_axes_combo->currentData().toInt() & 2;
	for (size_t i = 0; i < m_eda_more_y_count; i++) spec.more_y << slot(m_eda_more_y[i].combo);
	spec.same_panel = m_eda_same_panel_check->isChecked();
	spec.x_scale = static_cast<AxisScale>(m_eda_x_scale_combo->currentData().toInt());
	spec.y_scale = static_cast<AxisScale>(m_eda_y_scale_combo->currentData().toInt());
	spec.pool = slot(m_eda_pool_combo);
	spec.style = slot(m_eda_style_combo);
	spec.label = slot(m_eda_label_combo);
	spec.path = slot(m_eda_path_combo);
	spec.color = slot(m_eda_color_combo);
	spec.cells = static_cast<eda::CellValue>(m_eda_cells_combo->currentData().toInt());
	spec.value = slot(m_eda_value_combo);
	spec.series = slot(m_eda_series_combo);
	spec.bins = m_bins_spin->value();
	spec.hist_show = m_eda_hist_show_combo->currentData().toString();
	spec.bandwidth = m_eda_bw_spin->value();
	spec.regression = m_eda_regline_check->isChecked();
	spec.loess = m_eda_loess_check->isChecked();
	spec.logistic = m_eda_logistic_check->isChecked();
	spec.span = m_eda_span_spin->value();
	spec.formant = m_eda_formant_check->isChecked();
	spec.means = m_eda_mean_check->isChecked();
	spec.ellipses = m_eda_ellipse_check->isChecked();
	spec.ellipse_level = m_eda_ellipse_spin->value();
	spec.contours = m_eda_contour_check->isChecked();
	spec.contour_levels = m_eda_contour_levels;
	spec.show_points = m_eda_show_points_check->isChecked();
	spec.formant_pair = edaFormantPair();
	spec.formant_scale = static_cast<FormantScale>(m_eda_scale_combo->currentData().toInt());
	spec.align = static_cast<eda::TimeAlignment>(m_eda_align_combo->currentData().toInt());
	spec.tracks = m_eda_tracks_check->isChecked();
	spec.smooth = m_eda_smooth_check->isChecked();
	spec.centre = m_eda_centre_combo->currentData().toString();
	spec.bar_layout = static_cast<PlotWidget::BarLayout>(m_eda_bar_layout_combo->currentData().toInt());
	spec.error_bar = static_cast<eda::ErrorBar>(m_eda_errbar_combo->currentData().toInt());
	spec.points = m_eda_points_check->isChecked();
	spec.violins = m_eda_violin_check->isChecked();
	spec.order = m_level_orders;
	spec.custom = m_eda_customization;
	spec.custom.colors = m_plot_colors;
	spec.custom.font = m_plot_font;
	spec.custom.font_size = m_plot_font_size;
	if (spec.type == EdaPlotType::FormantChart && spec.formant_pair == FormantPair::F1F2F3)
	{
		spec.yaw = m_eda_plot->yaw3D();
		spec.pitch = m_eda_plot->pitch3D();
	}
	ExplorePlotter::cleanOptions(spec, m_analysis->has_source() ? m_analysis->data() : nullptr);
	return spec;
}

void AnalysisView::setExploreSpec(const ExploreSpec &spec)
{
	// Set every choice with its signals blocked, then draw once.
	auto set_data = [](QComboBox *combo, const QVariant &value) {
		QSignalBlocker blocker(combo);
		int i = combo->findData(value);
		if (i >= 0) combo->setCurrentIndex(i);
	};
	auto set_slot = [](QComboBox *combo, const QString &name) {
		QSignalBlocker blocker(combo);
		int i = name.isEmpty() ? 0 : combo->findText(name);
		combo->setCurrentIndex(i > 0 ? i : 0);
	};
	auto set_check = [](QAbstractButton *check, bool on) {
		QSignalBlocker blocker(check);
		check->setChecked(on);
	};
	auto set_value = [](auto *spin, auto value) {
		QSignalBlocker blocker(spin);
		spin->setValue(value);
	};

	set_data(m_eda_plot_type_combo, (int) spec.type);
	m_last_eda_plot_type = spec.type;
	set_data(m_eda_formant_pair_combo, (int) spec.formant_pair);
	set_data(m_eda_scale_combo, (int) spec.formant_scale);
	// Slot names of the type (Time, F1, F2...), without picking columns: the spec gives them.
	applyEdaPlotTypeDefaults(spec.type);
	if (spec.type == EdaPlotType::FormantChart)
		applyFormantPair(false);

	set_slot(m_eda_x_combo, spec.x);
	set_slot(m_eda_y_combo, spec.y);
	set_slot(m_eda_z_combo, spec.z);
	set_slot(m_eda_group_combo, spec.group);
	set_slot(m_eda_facet_combo, spec.facet);
	set_slot(m_eda_facet_rows_combo, spec.facet_rows);
	set_data(m_eda_axes_combo, (spec.free_x ? 1 : 0) + (spec.free_y ? 2 : 0));
	setMeasurements(spec.more_y);
	set_check(m_eda_same_panel_check, spec.same_panel);
	set_data(m_eda_x_scale_combo, (int) spec.x_scale);
	set_data(m_eda_y_scale_combo, (int) spec.y_scale);
	m_eda_x_scale = spec.x_scale;
	m_eda_y_scale = spec.y_scale;
	set_slot(m_eda_pool_combo, spec.pool);
	set_slot(m_eda_style_combo, spec.style);
	set_slot(m_eda_label_combo, spec.label);
	set_slot(m_eda_path_combo, spec.path);
	set_slot(m_eda_color_combo, spec.color);
	set_data(m_eda_cells_combo, (int) spec.cells);
	set_slot(m_eda_value_combo, spec.value);
	set_slot(m_eda_series_combo, spec.series);
	set_value(m_bins_spin, spec.bins);
	set_data(m_eda_hist_show_combo, spec.hist_show);
	set_value(m_eda_bw_spin, spec.bandwidth);
	set_value(m_eda_bw_slider, int(std::lround(spec.bandwidth * 100)));
	set_check(m_eda_regline_check, spec.regression);
	set_check(m_eda_loess_check, spec.loess);
	set_check(m_eda_logistic_check, spec.logistic);
	set_value(m_eda_span_spin, spec.span);
	set_check(m_eda_formant_check, spec.formant);
	set_check(m_eda_mean_check, spec.means);
	set_check(m_eda_ellipse_check, spec.ellipses);
	set_value(m_eda_ellipse_spin, spec.ellipse_level);
	set_check(m_eda_contour_check, spec.contours);
	m_eda_contour_levels = spec.contour_levels;
	set_check(m_eda_show_points_check, spec.show_points);
	set_data(m_eda_align_combo, (int) spec.align);
	set_check(m_eda_tracks_check, spec.tracks);
	set_check(m_eda_smooth_check, spec.smooth);
	set_data(m_eda_centre_combo, spec.centre);
	set_data(m_eda_bar_layout_combo, (int) spec.bar_layout);
	set_data(m_eda_errbar_combo, (int) spec.error_bar);
	set_check(m_eda_points_check, spec.points);
	set_check(m_eda_violin_check, spec.violins);
	m_eda_customization = spec.custom;
	replaceLevelOrders(spec.order);
	setPlotColors(spec.custom.colors);
	setPlotTextStyle(spec.custom.font, spec.custom.font_size);
	if (std::isfinite(spec.yaw) && std::isfinite(spec.pitch))
		m_eda_plot->setView3D(spec.yaw, spec.pitch);
	onEdaChanged();
}

ExplorePlotter AnalysisView::edaPlotter()
{
	const DataTable *data = m_analysis->has_source() ? m_analysis->data() : nullptr;
	return ExplorePlotter(exploreSpec(), data, [this](const QString &name) { return buildVirtualEdaCells(name); });
}

void AnalysisView::applyEdaControls(const ExploreControls &ctl)
{
	m_bins_label->setVisible(ctl.bins_label);
	m_bins_spin->setVisible(ctl.bins_spin);
	m_eda_regline_check->setVisible(ctl.regline_check);
	m_eda_hist_show_label->setVisible(ctl.hist_show_label);
	m_eda_hist_show_combo->setVisible(ctl.hist_show_combo);
	m_eda_bw_label->setVisible(ctl.bw_label);
	m_eda_bw_slider->setVisible(ctl.bw_slider);
	m_eda_bw_spin->setVisible(ctl.bw_spin);
	m_eda_group_label->setVisible(ctl.group_label);
	m_eda_group_combo->setVisible(ctl.group_combo);
	m_eda_pool_label->setVisible(ctl.pool_label);
	m_eda_pool_combo->setVisible(ctl.pool_combo);
	m_eda_style_label->setVisible(ctl.style_label);
	m_eda_style_combo->setVisible(ctl.style_combo);
	m_eda_label_label->setVisible(ctl.label_label);
	m_eda_label_combo->setVisible(ctl.label_combo);
	m_eda_path_label->setVisible(ctl.path_label);
	m_eda_path_combo->setVisible(ctl.path_combo);
	m_eda_color_label->setVisible(ctl.color_label);
	m_eda_color_combo->setVisible(ctl.color_combo);
	m_eda_cells_label->setVisible(ctl.cells_label);
	m_eda_cells_combo->setVisible(ctl.cells_combo);
	m_eda_value_label->setVisible(ctl.value_label);
	m_eda_value_combo->setVisible(ctl.value_combo);
	m_eda_color_limits = ctl.color_limits;
	m_eda_facet_label->setVisible(ctl.facet_label);
	m_eda_facet_combo->setVisible(ctl.facet_combo);
	m_eda_facet_rows_label->setVisible(ctl.facet_rows_label);
	m_eda_facet_rows_combo->setVisible(ctl.facet_rows_combo);
	m_eda_axes_label->setVisible(ctl.axes_label);
	m_eda_axes_combo->setVisible(ctl.axes_combo);
	m_eda_facet_ncols = ctl.facet_ncols;
	for (size_t i = 0; i < m_eda_more_y.size(); i++) m_eda_more_y[i].box->setVisible(ctl.more_y && i < m_eda_more_y_count);
	m_eda_add_y_button->setVisible(ctl.more_y && m_eda_more_y_count < m_eda_more_y.size());
	m_eda_same_panel_check->setVisible(ctl.same_panel_check);
	m_eda_x_scale_label->setVisible(ctl.x_scale_label);
	m_eda_x_scale_combo->setVisible(ctl.x_scale_combo);
	m_eda_y_scale_label->setVisible(ctl.y_scale_label);
	m_eda_y_scale_combo->setVisible(ctl.y_scale_combo);
	m_eda_mean_check->setVisible(ctl.mean_check);
	m_eda_ellipse_check->setVisible(ctl.ellipse_check);
	m_eda_ellipse_spin->setVisible(ctl.ellipse_spin);
	m_eda_contour_check->setVisible(ctl.contour_check);
	m_eda_show_points_check->setVisible(ctl.show_points_check);
	m_eda_formant_check->setVisible(ctl.formant_check);
	m_eda_series_label->setVisible(ctl.series_label);
	m_eda_series_combo->setVisible(ctl.series_combo);
	m_eda_align_label->setVisible(ctl.align_label);
	m_eda_align_combo->setVisible(ctl.align_combo);
	m_eda_align_combo->setEnabled(ctl.align_combo_enabled);
	m_eda_tracks_check->setVisible(ctl.tracks_check);
	m_eda_tracks_check->setEnabled(ctl.tracks_check_enabled);
	m_eda_smooth_check->setVisible(ctl.smooth_check);
	m_eda_centre_label->setVisible(ctl.centre_label);
	m_eda_centre_combo->setVisible(ctl.centre_combo);
	m_eda_bar_layout_label->setVisible(ctl.bar_layout_label);
	m_eda_bar_layout_combo->setVisible(ctl.bar_layout_combo);
	m_eda_errbar_label->setVisible(ctl.errbar_label);
	m_eda_errbar_combo->setVisible(ctl.errbar_combo);
	m_eda_points_check->setVisible(ctl.points_check);
	m_eda_violin_check->setVisible(ctl.violin_check);
	m_eda_loess_check->setVisible(ctl.loess_check);
	m_eda_logistic_check->setVisible(ctl.logistic_check);
	m_eda_formant_pair_label->setVisible(ctl.formant_pair_label);
	m_eda_formant_pair_combo->setVisible(ctl.formant_pair_combo);
	m_eda_scale_label->setVisible(ctl.scale_label);
	m_eda_scale_combo->setVisible(ctl.scale_combo);
	m_eda_z_slot_label->setVisible(ctl.z_slot_label);
	m_eda_z_combo->setVisible(ctl.z_combo);
	m_eda_span_label->setVisible(ctl.span_label);
	m_eda_span_spin->setVisible(ctl.span_spin);
	// Texts that depend on the plot; left as they are when the plot does not set them.
	if (!ctl.bins_spin_tooltip.isEmpty()) m_bins_spin->setToolTip(ctl.bins_spin_tooltip);
	if (!ctl.tracks_check_tooltip.isEmpty()) m_eda_tracks_check->setToolTip(ctl.tracks_check_tooltip);
	if (!ctl.centre_combo_tooltip.isEmpty()) m_eda_centre_combo->setToolTip(ctl.centre_combo_tooltip);
	if (!ctl.mean_check_tooltip.isEmpty()) m_eda_mean_check->setToolTip(ctl.mean_check_tooltip);
	if (!ctl.ellipse_check_text.isEmpty()) m_eda_ellipse_check->setText(ctl.ellipse_check_text);
	if (!ctl.ellipse_check_tooltip.isEmpty()) m_eda_ellipse_check->setToolTip(ctl.ellipse_check_tooltip);
	if (!ctl.contour_check_tooltip.isEmpty()) m_eda_contour_check->setToolTip(ctl.contour_check_tooltip);
}

void AnalysisView::updateEdaPlot()
{
	auto plotter = edaPlotter();
	plotter.render(m_eda_plot);
	applyEdaControls(plotter.controls());
	setEdaHint(plotter.hint().isEmpty() ? plotter.note() : plotter.hint());
	m_eda_level_variables = plotter.levelVariables();
	m_eda_order_action->setEnabled(!m_eda_level_variables.isEmpty());
}


void AnalysisView::updateEdaSummary()
{
	m_eda_summary->clear();
	m_eda_summary->setRowCount(0);
	m_eda_summary->setColumnCount(0);

	m_eda_summary_data = edaPlotter().summary();
	const auto &table = m_eda_summary_data;
	if (table.isEmpty()) return;
	m_eda_summary->setColumnCount(table.headers.size());
	m_eda_summary->setHorizontalHeaderLabels(table.headers);
	m_eda_summary->setRowCount((int) table.rows.size());
	for (int i = 0; i < (int) table.rows.size(); i++)
	{
		const auto &row = table.rows[size_t(i)];
		for (int j = 0; j < row.size() && j < table.headers.size(); j++)
		{
			// Leading key columns (Facet, then the mode's own keys) are left-aligned; statistics are right-aligned.
			auto *item = new QTableWidgetItem(row[j]);
			if (j >= table.key_count) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
			m_eda_summary->setItem(i, j, item);
		}
	}
	m_eda_summary->resizeColumnsToContents();
}

} // namespace phonometrica
