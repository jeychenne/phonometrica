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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/gui/signal_figure_dialog.hpp>
#include <phon/gui/background_task.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// Item data in the panel list.
enum PanelRole
{
	KindRole = Qt::UserRole,
	ChannelRole,
	WeightRole,
	AutoRangeRole,
	YMinRole,
	YMaxRole,
	PulsesRole,
	FormantsRole,
	OverlayRole,
	ScaleRole,
	DotsRole
};

// Item data in the layer list.
constexpr int LayerRole = Qt::UserRole;

struct SizePreset
{
	const char *name;
	double width_cm;
	double height_cm;
};

const SizePreset SIZE_PRESETS[] = {
	{QT_TRANSLATE_NOOP("SignalFigureDialog", "Single column (8.5 × 6 cm)"), 8.5, 6},
	{QT_TRANSLATE_NOOP("SignalFigureDialog", "One and a half columns (12 × 8 cm)"), 12, 8},
	{QT_TRANSLATE_NOOP("SignalFigureDialog", "Double column (17.5 × 10 cm)"), 17.5, 10},
	{QT_TRANSLATE_NOOP("SignalFigureDialog", "Slide 16:9 (25.4 × 14.3 cm)"), 25.4, 14.2875},
};

constexpr double CM_PER_INCH = 2.54;

// The Project column of the layer list: disabled (greyed out, not clickable) on the rows of hidden layers.
class ProjectColumnDelegate final : public QStyledItemDelegate
{
public:

	using QStyledItemDelegate::QStyledItemDelegate;

protected:

	void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
	{
		QStyledItemDelegate::initStyleOption(option, index);
		if (!layerShown(index))
		{
			option->state &= ~QStyle::State_Enabled;
			option->palette.setCurrentColorGroup(QPalette::Disabled);
		}
	}

	bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
	                 const QModelIndex &index) override
	{
		if (!layerShown(index))
			return false;
		return QStyledItemDelegate::editorEvent(event, model, option, index);
	}

private:

	static bool layerShown(const QModelIndex &index)
	{
		return index.siblingAtColumn(0).data(Qt::CheckStateRole).toInt() == Qt::Checked;
	}
};

} // namespace


// ─────────────────────────────────────────────────
//  Preview
// ─────────────────────────────────────────────────

SignalFigurePreview::SignalFigurePreview(QWidget *parent) :
	QWidget(parent)
{
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	setMinimumSize(320, 220);
}

void SignalFigurePreview::setFigure(const SignalFigureSpec *spec, const SignalFigureData *data)
{
	m_spec = spec;
	m_data = data;
	update();
}

void SignalFigurePreview::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.fillRect(rect(), Theme::color(ThemeRole::Lane));
	if (!m_spec || !m_data)
		return;

	const double W = m_spec->widthPt(), H = m_spec->heightPt();
	if (!(W > 0) || !(H > 0))
		return;

	// Fit the page, with a margin around it.
	const double margin = 16;
	const double scale = (std::min)((width() - 2 * margin) / W, (height() - 2 * margin) / H);
	if (!(scale > 0))
		return;
	// A point is 96/72 pixels on a 96 dpi screen.
	m_zoom = scale * 72.0 / 96.0;

	QRectF page((width() - W * scale) / 2, (height() - H * scale) / 2, W * scale, H * scale);
	p.setPen(QPen(Theme::color(ThemeRole::BorderStrong), 1));
	p.drawRect(page.adjusted(-0.5, -0.5, 0.5, 0.5));

	p.translate(page.topLeft());
	p.scale(scale, scale);
	renderSignalFigure(p, *m_spec, *m_data);
}


// ─────────────────────────────────────────────────
//  Dialog
// ─────────────────────────────────────────────────

SignalFigureDialog::SignalFigureDialog(const SignalFigureSpec &spec, const Handle<Sound> &sound,
                                       const Handle<Annotation> &annot, TimeModel *model, const QString &base_name,
                                       QWidget *parent) :
	QDialog(parent), m_sound(sound), m_annot(annot), m_model(model), m_base_name(base_name), m_spec(spec)
{
	setWindowTitle(tr("Export figure"));
	setAttribute(Qt::WA_DeleteOnClose);
	m_spec.loadStyle();
	m_settings = FigureAnalysisSettings::fromSettings(*m_sound);

	m_task = new BackgroundTask(this);
	m_debounce = new QTimer(this);
	m_debounce->setSingleShot(true);
	m_debounce->setInterval(150);
	connect(m_debounce, &QTimer::timeout, this, [this]() {
		// Launch the computation of the data for the current spec.
		m_settings = FigureAnalysisSettings::fromSettings(*m_sound);
		struct Job
		{
			Sound *sound;
			SignalFigureSpec spec;
			FigureAnalysisSettings settings;
			quint64 generation;
			std::vector<FigurePanelData> result;
		};
		auto job = std::make_shared<Job>();
		job->sound = m_sound.get();
		job->spec = m_spec;
		job->settings = m_settings;
		job->generation = m_generation;
		m_task->run([job]() {
			job->result = computeFigurePanels(*job->sound, job->spec, job->settings);
		}, [this, job]() {
			if (job->generation != m_generation)
				return; // the figure has changed since: a newer computation is on its way
			m_data.panels = std::move(job->result);
			m_data_spec = job->spec;
			m_data_pending = false;
			m_preview->update();
			updateButtons();
			// The automatic range of the selected panel is now known.
			showPanelOptions();
		});
	});

	auto *splitter = new QSplitter(Qt::Horizontal, this);
	auto *scroll = new QScrollArea(splitter);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *settings_panel = createSettingsPanel();
	scroll->setWidget(settings_panel);
	// Never narrower than the settings need, vertical scroll bar included (the horizontal one is off: a narrower
	// column would cut the right side of the group boxes).
	settings_panel->adjustSize();
	const int settings_width = settings_panel->minimumSizeHint().width()
		+ scroll->verticalScrollBar()->sizeHint().width() + 2 * scroll->frameWidth();
	scroll->setMinimumWidth((std::max)(340, settings_width));

	m_preview = new SignalFigurePreview(splitter);
	splitter->addWidget(scroll);
	splitter->addWidget(m_preview);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	splitter->setChildrenCollapsible(false);
	const int left_width = (std::max)(scroll->minimumWidth(), settings_panel->sizeHint().width()
		+ scroll->verticalScrollBar()->sizeHint().width() + 2 * scroll->frameWidth());
	splitter->setSizes({left_width, 1100 - left_width});

	m_status = new QLabel(this);
	m_copy_button = new QPushButton(tr("Copy"), this);
	m_copy_button->setToolTip(tr("Copy the figure to the clipboard, as an image and as SVG"));
	m_save_button = new QPushButton(tr("Save as..."), this);
	m_save_button->setDefault(true);
	auto *close_button = new QPushButton(tr("Close"), this);
	connect(m_copy_button, &QPushButton::clicked, this, &SignalFigureDialog::onCopy);
	connect(m_save_button, &QPushButton::clicked, this, &SignalFigureDialog::onSave);
	connect(close_button, &QPushButton::clicked, this, &QDialog::close);

	// The question mark, as elsewhere in the interface.
	auto *help_button = new QToolButton(this);
	help_button->setIcon(Theme::icon(QStringLiteral(":/icons/circle-help.svg")));
	help_button->setToolTip(tr("Help"));
	help_button->setAutoRaise(true);
	connect(help_button, &QToolButton::clicked, this, [this]() {
		HelpBrowser::showPage(QStringLiteral("figures"), this);
	});

	auto *buttons = new QHBoxLayout;
	buttons->addWidget(help_button);
	buttons->addWidget(m_status, 1);
	buttons->addWidget(m_copy_button);
	buttons->addWidget(m_save_button);
	buttons->addWidget(close_button);

	auto *layout = new QVBoxLayout(this);
	layout->addWidget(splitter, 1);
	layout->addLayout(buttons);
	resize(1100, 680);

	if (m_model)
	{
		connect(m_model, &TimeModel::viewportChanged, this, [this]() {
			if (RangeMode(m_range_combo->currentIndex()) == RangeMode::Window) updateRangeFromModel();
		});
		connect(m_model, &TimeModel::selectionChanged, this, [this]() {
			if (RangeMode(m_range_combo->currentIndex()) == RangeMode::Selection) updateRangeFromModel();
			updateButtons();
		});
		connect(m_model, &TimeModel::selectionCleared, this, [this]() { updateButtons(); });
	}

	m_preview->setFigure(&m_spec, &m_data);
	// Reads the range for the current mode, then the whole spec.
	updateRangeFromModel();
}

SignalFigureDialog::~SignalFigureDialog()
{
	// The worker reads the sound, which this dialog keeps alive.
	m_task->wait();
}

QWidget *SignalFigureDialog::createSettingsPanel()
{
	auto *panel = new QWidget;
	auto *layout = new QVBoxLayout(panel);
	m_updating = true;

	auto spin = [panel](double min, double max, int decimals, double step, const QString &suffix = QString()) {
		auto *s = new QDoubleSpinBox(panel);
		s->setRange(min, max);
		s->setDecimals(decimals);
		s->setSingleStep(step);
		s->setSuffix(suffix);
		s->setKeyboardTracking(false);
		return s;
	};
	auto changed = [this]() {
		if (!m_updating) onSpecChanged();
	};

	// ── Range ──
	auto *range_group = new QGroupBox(tr("Time range"), panel);
	auto *range_form = new QFormLayout(range_group);
	m_range_combo = new QComboBox(range_group);
	m_range_combo->addItems({tr("Visible window"), tr("Selection"), tr("Whole file"), tr("Custom")});
	const double duration = m_sound->duration();
	m_from_spin = spin(0, duration, 4, 0.01, tr(" s"));
	m_to_spin = spin(0, duration, 4, 0.01, tr(" s"));
	m_from_spin->setValue(m_spec.t1);
	m_to_spin->setValue(m_spec.t2);
	m_relative_check = new QCheckBox(tr("Start the time axis at 0"), range_group);
	m_relative_check->setChecked(m_spec.relative_time);
	m_time_labels_combo = new QComboBox(range_group);
	m_time_labels_combo->addItems({tr("Regular ticks"), tr("Start and end only")});
	m_time_labels_combo->setCurrentIndex(m_spec.time_ends_only ? 1 : 0);
	range_form->addRow(tr("Show:"), m_range_combo);
	range_form->addRow(tr("From:"), m_from_spin);
	range_form->addRow(tr("To:"), m_to_spin);
	range_form->addRow(tr("Time labels:"), m_time_labels_combo);
	range_form->addRow(m_relative_check);
	layout->addWidget(range_group);

	// Start from the selection when there is one, else from the visible window.
	bool has_selection = m_model && m_model->hasSpanSelection();
	m_range_combo->setCurrentIndex(int(has_selection ? RangeMode::Selection : RangeMode::Window));

	connect(m_range_combo, &QComboBox::currentIndexChanged, this, [this]() {
		bool custom = RangeMode(m_range_combo->currentIndex()) == RangeMode::Custom;
		m_from_spin->setEnabled(custom);
		m_to_spin->setEnabled(custom);
		updateRangeFromModel();
	});
	connect(m_from_spin, &QDoubleSpinBox::valueChanged, this, changed);
	connect(m_to_spin, &QDoubleSpinBox::valueChanged, this, changed);
	connect(m_relative_check, &QCheckBox::toggled, this, changed);
	connect(m_time_labels_combo, &QComboBox::currentIndexChanged, this, changed);

	// ── Panels ──
	auto *panel_group = new QGroupBox(tr("Signal panels"), panel);
	auto *panel_layout = new QVBoxLayout(panel_group);
	auto *panel_hint = new QLabel(tr("Tick the panels to show; drag them to change their order."), panel_group);
	panel_hint->setWordWrap(true);
	m_panel_tree = new QTreeWidget(panel_group);
	m_panel_tree->setHeaderHidden(true);
	m_panel_tree->setRootIsDecorated(false);
	m_panel_tree->setDragDropMode(QAbstractItemView::InternalMove);
	m_panel_tree->setDefaultDropAction(Qt::MoveAction);

	panel_layout->addWidget(panel_hint);
	panel_layout->addWidget(m_panel_tree);

	m_panel_options = new QWidget(panel_group);
	auto *options_layout = new QVBoxLayout(m_panel_options);
	options_layout->setContentsMargins(0, 0, 0, 0);
	auto *options_title = new QLabel(tr("Selected panel:"), m_panel_options);
	QFont bold = options_title->font();
	bold.setBold(true);
	options_title->setFont(bold);
	options_layout->addWidget(options_title);
	auto *options_form = new QFormLayout;
	m_options_form = options_form;
	options_layout->addLayout(options_form);
	m_weight_spin = spin(0.1, 10, 2, 0.1);
	m_weight_spin->setToolTip(tr("Height of the panel relative to the other panels"));
	m_auto_range_check = new QCheckBox(tr("Automatic range"), m_panel_options);
	m_ymin_spin = spin(-1e6, 1e6, 3, 1);
	m_ymax_spin = spin(-1e6, 1e6, 3, 1);
	options_form->addRow(tr("Relative height:"), m_weight_spin);
	options_form->addRow(m_auto_range_check);
	options_form->addRow(tr("Minimum:"), m_ymin_spin);
	options_form->addRow(tr("Maximum:"), m_ymax_spin);
	// Overlays and styles: only those that apply to the selected kind of panel are shown (see showPanelOptions).
	m_pulses_check = new QCheckBox(tr("Glottal pulses"), m_panel_options);
	m_formants_check = new QCheckBox(tr("Formants"), m_panel_options);
	m_overlay_check = new QCheckBox(tr("Pitch contour (axis on the right)"), m_panel_options);
	m_scale_combo = new QComboBox(m_panel_options);
	m_scale_combo->addItems({tr("Linear (Hz)"), tr("Logarithmic (Hz)"), tr("Semitones re 100 Hz")});
	m_dots_check = new QCheckBox(tr("Draw pitch as dots"), m_panel_options);
	options_form->addRow(m_pulses_check);
	options_form->addRow(m_formants_check);
	options_form->addRow(m_overlay_check);
	options_form->addRow(tr("Pitch scale:"), m_scale_combo);
	options_form->addRow(m_dots_check);

	// For all the panels, unlike the options below which are for the selected one.
	auto *labels_form = new QFormLayout;
	m_y_labels_combo = new QComboBox(panel_group);
	m_y_labels_combo->addItems({tr("Regular ticks"), tr("Ends of the axis only")});
	m_y_labels_combo->setCurrentIndex(m_spec.y_ends_only ? 1 : 0);
	m_y_labels_combo->setToolTip(tr("Labels of the y axes of all the panels"));
	labels_form->addRow(tr("Y-axis labels:"), m_y_labels_combo);
	panel_layout->addLayout(labels_form);
	panel_layout->addWidget(m_panel_options);
	layout->addWidget(panel_group);

	connect(m_panel_tree, &QTreeWidget::currentItemChanged, this, [this]() { showPanelOptions(); });
	connect(m_panel_tree, &QTreeWidget::itemChanged, this, changed);
	// A drag and drop removes the item and inserts it elsewhere: read the new order once it is done.
	connect(m_panel_tree->model(), &QAbstractItemModel::rowsInserted, this, [this]() {
		QTimer::singleShot(0, this, [this]() { if (!m_updating) onSpecChanged(); });
	});
	for (auto *w : {m_weight_spin, m_ymin_spin, m_ymax_spin})
		connect(w, &QDoubleSpinBox::valueChanged, this, [this]() { storePanelOptions(); });
	for (auto *w : {m_auto_range_check, m_pulses_check, m_formants_check, m_overlay_check, m_dots_check})
		connect(w, &QCheckBox::toggled, this, [this]() { storePanelOptions(); });
	connect(m_scale_combo, &QComboBox::currentIndexChanged, this, [this]() { storePanelOptions(); });
	connect(m_y_labels_combo, &QComboBox::currentIndexChanged, this, changed);

	// ── Layers ──
	if (m_annot)
	{
		auto *layer_group = new QGroupBox(tr("Annotation layers"), panel);
		auto *layer_layout = new QVBoxLayout(layer_group);
		m_layer_tree = new QTreeWidget(layer_group);
		m_layer_tree->setColumnCount(2);
		m_layer_tree->setHeaderLabels({tr("Layer"), tr("Project")});
		m_layer_tree->setRootIsDecorated(false);
		m_layer_tree->setDragDropMode(QAbstractItemView::InternalMove);
		m_layer_tree->setDefaultDropAction(Qt::MoveAction);
		m_layer_tree->header()->setStretchLastSection(false);
		m_layer_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
		m_layer_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

		m_layer_tree->setToolTip(tr("Tick the layers to show, and in the Project column those whose anchors are drawn "
		                           "across the signal panels; drag them to change their order."));
		m_layer_tree->setItemDelegateForColumn(1, new ProjectColumnDelegate(m_layer_tree));
		layer_layout->addWidget(m_layer_tree);

		// With many layers, ticking them one by one is tedious.
		auto *show_all = new QPushButton(tr("Show all"), layer_group);
		auto *hide_all = new QPushButton(tr("Hide all"), layer_group);
		auto *layer_buttons = new QHBoxLayout;
		layer_buttons->addWidget(show_all);
		layer_buttons->addWidget(hide_all);
		layer_buttons->addStretch(1);
		layer_layout->addLayout(layer_buttons);
		auto set_all = [this](bool shown) {
			m_updating = true;
			for (int i = 0; i < m_layer_tree->topLevelItemCount(); i++)
				m_layer_tree->topLevelItem(i)->setCheckState(0, shown ? Qt::Checked : Qt::Unchecked);
			m_updating = false;
			m_layer_tree->viewport()->update();
			onSpecChanged();
		};
		connect(show_all, &QPushButton::clicked, this, [set_all]() { set_all(true); });
		connect(hide_all, &QPushButton::clicked, this, [set_all]() { set_all(false); });

		auto *layer_form = new QFormLayout;
		m_layer_height_spin = spin(0.1, 2, 2, 0.05);
		m_layer_height_spin->setToolTip(tr("Height of a layer relative to a signal panel"));
		m_layer_names_check = new QCheckBox(tr("Show layer names"), layer_group);
		m_anchor_style_combo = new QComboBox(layer_group);
		m_anchor_style_combo->addItems({tr("Dashed"), tr("Dotted"), tr("Solid")});
		m_anchor_width_spin = spin(0.1, 4, 2, 0.1, tr(" pt"));
		m_continuous_check = new QCheckBox(tr("Continuous lines down to the layer"), layer_group);
		m_continuous_check->setToolTip(tr("Draw each anchor as one line from the top panel down to its layer, "
		                                  "instead of one line in each signal panel"));
		m_project_check = new QCheckBox(tr("Project anchors onto the signal panels"), layer_group);
		m_project_check->setToolTip(tr("Draw the anchors of the layers ticked in the Project column across the "
		                               "waveform, spectrogram and other signal panels"));
		layer_form->addRow(tr("Layer height:"), m_layer_height_spin);
		layer_form->addRow(m_layer_names_check);
		layer_form->addRow(m_project_check);
		layer_form->addRow(tr("Anchor lines:"), m_anchor_style_combo);
		layer_form->addRow(tr("Line width:"), m_anchor_width_spin);
		layer_form->addRow(m_continuous_check);
		layer_layout->addLayout(layer_form);
		layout->addWidget(layer_group);

		m_layer_height_spin->setValue(m_spec.layer_height);
		m_layer_names_check->setChecked(m_spec.layer_names);
		m_anchor_style_combo->setCurrentIndex(m_spec.anchor_style == Qt::DotLine ? 1
		                                        : m_spec.anchor_style == Qt::SolidLine ? 2 : 0);
		m_anchor_width_spin->setValue(m_spec.anchor_width);
		m_continuous_check->setChecked(m_spec.continuous_anchors);
		m_project_check->setChecked(m_spec.project_anchors);
		auto enable_projection = [this](bool on) {
			m_anchor_style_combo->setEnabled(on);
			m_anchor_width_spin->setEnabled(on);
			m_continuous_check->setEnabled(on);
		};
		enable_projection(m_spec.project_anchors);
		connect(m_project_check, &QCheckBox::toggled, this, enable_projection);
		connect(m_project_check, &QCheckBox::toggled, this, changed);

		connect(m_layer_tree, &QTreeWidget::itemChanged, this, changed);
		// Hiding or showing a layer greys out or enables its Project box, in the other column.
		connect(m_layer_tree, &QTreeWidget::itemChanged, m_layer_tree->viewport(), qOverload<>(&QWidget::update));
		connect(m_layer_tree->model(), &QAbstractItemModel::rowsInserted, this, [this]() {
			QTimer::singleShot(0, this, [this]() { if (!m_updating) onSpecChanged(); });
		});
		connect(m_layer_height_spin, &QDoubleSpinBox::valueChanged, this, changed);
		connect(m_layer_names_check, &QCheckBox::toggled, this, changed);
		connect(m_anchor_style_combo, &QComboBox::currentIndexChanged, this, changed);
		connect(m_anchor_width_spin, &QDoubleSpinBox::valueChanged, this, changed);
		connect(m_continuous_check, &QCheckBox::toggled, this, changed);
	}

	// ── Size and style ──
	auto *style_group = new QGroupBox(tr("Size and style"), panel);
	auto *style_form = new QFormLayout(style_group);
	m_preset_combo = new QComboBox(style_group);
	m_preset_combo->addItem(tr("Custom size"));
	for (auto &preset : SIZE_PRESETS)
		m_preset_combo->addItem(tr(preset.name));
	m_unit_combo = new QComboBox(style_group);
	m_unit_combo->addItems({tr("cm"), tr("in")});
	m_unit_combo->setCurrentIndex(m_spec.inches ? 1 : 0);
	m_width_spin = spin(0.5, 100, 2, 0.5);
	m_height_spin = spin(0.5, 100, 2, 0.5);
	m_width_spin->setValue(fromCm(m_spec.width_cm));
	m_height_spin->setValue(fromCm(m_spec.height_cm));
	auto *size_row = new QHBoxLayout;
	size_row->addWidget(m_width_spin, 1);
	size_row->addWidget(new QLabel(QStringLiteral("×"), style_group));
	size_row->addWidget(m_height_spin, 1);
	size_row->addWidget(m_unit_combo);

	m_font_combo = new QFontComboBox(style_group);
	m_font_combo->setCurrentFont(QFont(m_spec.fontFamily()));
	m_font_size_spin = spin(4, 36, 1, 0.5, tr(" pt"));
	m_font_size_spin->setValue(m_spec.font_size);
	m_dpi_spin = new QSpinBox(style_group);
	m_dpi_spin->setRange(72, 2400);
	m_dpi_spin->setSingleStep(50);
	m_dpi_spin->setSuffix(tr(" dpi"));
	m_dpi_spin->setKeyboardTracking(false);
	m_dpi_spin->setValue(m_spec.dpi);
	m_dpi_spin->setToolTip(tr("Resolution of PNG and TIFF files, and of the spectrogram in PDF and SVG files"));
	m_colour_check = new QCheckBox(tr("Colour (greyscale otherwise)"), style_group);
	m_colour_check->setChecked(m_spec.colour);
	m_title_edit = new QLineEdit(style_group);
	m_title_edit->setPlaceholderText(tr("No title"));

	style_form->addRow(tr("Preset:"), m_preset_combo);
	style_form->addRow(tr("Size:"), size_row);
	style_form->addRow(tr("Font:"), m_font_combo);
	style_form->addRow(tr("Font size:"), m_font_size_spin);
	style_form->addRow(tr("Resolution:"), m_dpi_spin);
	style_form->addRow(m_colour_check);
	style_form->addRow(tr("Title:"), m_title_edit);
	layout->addWidget(style_group);
	layout->addStretch(1);

	connect(m_preset_combo, &QComboBox::activated, this, &SignalFigureDialog::onPresetChanged);
	connect(m_unit_combo, &QComboBox::currentIndexChanged, this, &SignalFigureDialog::onUnitChanged);
	auto size_changed = [this]() {
		if (m_updating) return;
		m_preset_combo->setCurrentIndex(0);
		onSpecChanged();
	};
	connect(m_width_spin, &QDoubleSpinBox::valueChanged, this, size_changed);
	connect(m_height_spin, &QDoubleSpinBox::valueChanged, this, size_changed);
	connect(m_font_combo, &QFontComboBox::currentFontChanged, this, changed);
	connect(m_font_size_spin, &QDoubleSpinBox::valueChanged, this, changed);
	connect(m_dpi_spin, &QSpinBox::valueChanged, this, changed);
	connect(m_colour_check, &QCheckBox::toggled, this, changed);
	connect(m_title_edit, &QLineEdit::textChanged, this, changed);

	populatePanels();
	populateLayers();
	bool custom = RangeMode(m_range_combo->currentIndex()) == RangeMode::Custom;
	m_from_spin->setEnabled(custom);
	m_to_spin->setEnabled(custom);
	m_updating = false;

	return panel;
}

// Make a list just tall enough for its rows (up to `max_rows`), so that the settings column wastes no room.
static void fitTreeHeight(QTreeWidget *tree, int max_rows)
{
	int rows = (std::min)(tree->topLevelItemCount(), max_rows);
	int row_h = (tree->topLevelItemCount() > 0) ? tree->sizeHintForRow(0) : tree->fontMetrics().height() + 4;
	int header = tree->isHeaderHidden() ? 0 : tree->header()->sizeHint().height();
	tree->setFixedHeight((std::max)(rows, 2) * row_h + header + 2 * tree->frameWidth() + 2);
}

void SignalFigureDialog::populatePanels()
{
	// The panels of the view first, in the view's order, then those it does not show.
	const int nchannel = m_sound->nchannel();
	std::vector<FigurePanel> all = m_spec.panels;
	auto has = [&](FigurePanelKind kind, int channel) {
		return std::any_of(all.begin(), all.end(), [&](auto &p) { return p.kind == kind && p.channel == channel; });
	};
	for (auto kind : {FigurePanelKind::Waveform, FigurePanelKind::Spectrogram, FigurePanelKind::Pitch,
	                  FigurePanelKind::Intensity})
	{
		for (int c = (nchannel > 1 ? 0 : 1); c <= nchannel; c++)
		{
			if (!has(kind, c))
			{
				FigurePanel p;
				p.kind = kind;
				p.channel = c;
				p.visible = false;
				all.push_back(p);
			}
		}
	}

	m_panel_tree->clear();
	for (auto &p : all)
	{
		auto *item = new QTreeWidgetItem(m_panel_tree);
		item->setText(0, p.name(nchannel));
		item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsDragEnabled);
		item->setCheckState(0, p.visible ? Qt::Checked : Qt::Unchecked);
		item->setData(0, KindRole, int(p.kind));
		item->setData(0, ChannelRole, p.channel);
		item->setData(0, WeightRole, p.weight);
		item->setData(0, AutoRangeRole, p.auto_range);
		item->setData(0, YMinRole, p.y_min);
		item->setData(0, YMaxRole, p.y_max);
		item->setData(0, PulsesRole, p.pulses);
		item->setData(0, FormantsRole, p.formants);
		item->setData(0, OverlayRole, p.pitch_overlay);
		item->setData(0, ScaleRole, int(p.pitch_scale));
		item->setData(0, DotsRole, p.pitch_dots);
	}
	fitTreeHeight(m_panel_tree, 8);
	if (m_panel_tree->topLevelItemCount() > 0)
		m_panel_tree->setCurrentItem(m_panel_tree->topLevelItem(0));
	showPanelOptions();
}

void SignalFigureDialog::populateLayers()
{
	if (!m_layer_tree)
		return;

	m_layer_tree->clear();
	for (auto &layer : m_spec.layers)
	{
		auto *item = new QTreeWidgetItem(m_layer_tree);
		auto label = m_annot->get_layer_label(layer.index);
		QString name = QString::fromUtf8(label.data(), (int) label.size());
		if (name.isEmpty())
			name = tr("Layer %1").arg(layer.index + 1);
		item->setText(0, name);
		item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsDragEnabled);
		item->setCheckState(0, layer.visible ? Qt::Checked : Qt::Unchecked);
		item->setCheckState(1, layer.project ? Qt::Checked : Qt::Unchecked);
		item->setData(0, LayerRole, qlonglong(layer.index));
	}
	fitTreeHeight(m_layer_tree, 10);
}

void SignalFigureDialog::showPanelOptions()
{
	auto *item = m_panel_tree->currentItem();
	m_panel_options->setEnabled(item != nullptr);
	if (!item)
		return;

	bool was_updating = m_updating;
	m_updating = true;
	const auto kind = FigurePanelKind(item->data(0, KindRole).toInt());
	const bool automatic = item->data(0, AutoRangeRole).toBool();
	m_weight_spin->setValue(item->data(0, WeightRole).toDouble());
	m_auto_range_check->setChecked(automatic);

	const bool waveform = kind == FigurePanelKind::Waveform;
	const bool spectrogram = kind == FigurePanelKind::Spectrogram;
	const bool pitch = kind == FigurePanelKind::Pitch;
	m_pulses_check->setChecked(item->data(0, PulsesRole).toBool());
	m_formants_check->setChecked(item->data(0, FormantsRole).toBool());
	m_overlay_check->setChecked(item->data(0, OverlayRole).toBool());
	m_scale_combo->setCurrentIndex(item->data(0, ScaleRole).toInt());
	m_dots_check->setChecked(item->data(0, DotsRole).toBool());
	m_options_form->setRowVisible(m_pulses_check, waveform);
	m_options_form->setRowVisible(m_formants_check, spectrogram);
	m_options_form->setRowVisible(m_overlay_check, spectrogram);
	m_options_form->setRowVisible(m_scale_combo, pitch || spectrogram);
	m_options_form->setRowVisible(m_dots_check, pitch || spectrogram);
	const bool pitch_drawn = pitch || m_overlay_check->isChecked();
	m_scale_combo->setEnabled(pitch_drawn);
	m_dots_check->setEnabled(pitch_drawn);

	double lo = item->data(0, YMinRole).toDouble();
	double hi = item->data(0, YMaxRole).toDouble();
	if (automatic || !(hi > lo))
	{
		// Offer the range currently shown.
		FigurePanel p;
		p.kind = kind;
		p.channel = item->data(0, ChannelRole).toInt();
		SignalFigureSpec one;
		one.panels = {p};
		auto data = pendingFigurePanels(one, m_settings, m_sound->sample_rate() / 2.0);
		lo = data[0].auto_min;
		hi = data[0].auto_max;
		for (auto &d : m_data.panels)
		{
			if (d.kind == kind && d.channel == p.channel && d.ready && d.error.isEmpty())
			{
				lo = d.auto_min;
				hi = d.auto_max;
			}
		}
	}
	int decimals = (kind == FigurePanelKind::Waveform) ? 4 : 1;
	m_ymin_spin->setDecimals(decimals);
	m_ymax_spin->setDecimals(decimals);
	m_ymin_spin->setValue(lo);
	m_ymax_spin->setValue(hi);
	m_ymin_spin->setEnabled(!automatic);
	m_ymax_spin->setEnabled(!automatic);
	m_updating = was_updating;
}

void SignalFigureDialog::storePanelOptions()
{
	if (m_updating)
		return;
	auto *item = m_panel_tree->currentItem();
	if (!item)
		return;

	const bool automatic = m_auto_range_check->isChecked();
	m_ymin_spin->setEnabled(!automatic);
	m_ymax_spin->setEnabled(!automatic);

	m_updating = true; // setData emits itemChanged
	item->setData(0, WeightRole, m_weight_spin->value());
	item->setData(0, AutoRangeRole, automatic);
	item->setData(0, YMinRole, m_ymin_spin->value());
	item->setData(0, YMaxRole, m_ymax_spin->value());
	item->setData(0, PulsesRole, m_pulses_check->isChecked());
	item->setData(0, FormantsRole, m_formants_check->isChecked());
	item->setData(0, OverlayRole, m_overlay_check->isChecked());
	item->setData(0, ScaleRole, m_scale_combo->currentIndex());
	item->setData(0, DotsRole, m_dots_check->isChecked());
	m_updating = false;

	const bool pitch_drawn = FigurePanelKind(item->data(0, KindRole).toInt()) == FigurePanelKind::Pitch
	                         || m_overlay_check->isChecked();
	m_scale_combo->setEnabled(pitch_drawn);
	m_dots_check->setEnabled(pitch_drawn);
	onSpecChanged();
}

double SignalFigureDialog::toCm(double value) const
{
	return (m_unit_combo && m_unit_combo->currentIndex() == 1) ? value * CM_PER_INCH : value;
}

double SignalFigureDialog::fromCm(double cm) const
{
	bool inches = m_unit_combo ? m_unit_combo->currentIndex() == 1 : m_spec.inches;
	return inches ? cm / CM_PER_INCH : cm;
}

void SignalFigureDialog::onUnitChanged()
{
	if (m_updating)
		return;
	// The size stays the same, in the other unit.
	m_updating = true;
	m_width_spin->setValue(fromCm(m_spec.width_cm));
	m_height_spin->setValue(fromCm(m_spec.height_cm));
	m_updating = false;
	m_spec.inches = m_unit_combo->currentIndex() == 1;
}

void SignalFigureDialog::onPresetChanged(int index)
{
	if (index <= 0 || index > int(std::size(SIZE_PRESETS)))
		return;
	auto &preset = SIZE_PRESETS[index - 1];
	m_updating = true;
	m_width_spin->setValue(fromCm(preset.width_cm));
	m_height_spin->setValue(fromCm(preset.height_cm));
	m_updating = false;
	onSpecChanged();
}

void SignalFigureDialog::updateRangeFromModel()
{
	if (m_updating)
		return;

	double t1 = m_from_spin->value(), t2 = m_to_spin->value();
	switch (RangeMode(m_range_combo->currentIndex()))
	{
		case RangeMode::Window:
			if (m_model) { t1 = m_model->windowStart(); t2 = m_model->windowEnd(); }
			break;
		case RangeMode::Selection:
			if (m_model && m_model->hasSpanSelection())
			{
				t1 = (std::min)(m_model->selectionStart(), m_model->selectionEnd());
				t2 = (std::max)(m_model->selectionStart(), m_model->selectionEnd());
			}
			break;
		case RangeMode::File:
			t1 = 0;
			t2 = m_sound->duration();
			break;
		case RangeMode::Custom:
			break;
	}

	m_updating = true;
	m_from_spin->setValue(t1);
	m_to_spin->setValue(t2);
	m_updating = false;
	onSpecChanged();
}

void SignalFigureDialog::onSpecChanged()
{
	if (m_updating || !m_preview)
		return;

	// ── Content ──
	m_spec.t1 = m_from_spin->value();
	m_spec.t2 = m_to_spin->value();
	m_spec.relative_time = m_relative_check->isChecked();
	m_spec.time_ends_only = m_time_labels_combo->currentIndex() == 1;
	m_spec.y_ends_only = m_y_labels_combo->currentIndex() == 1;

	m_spec.panels.clear();
	for (int i = 0; i < m_panel_tree->topLevelItemCount(); i++)
	{
		auto *item = m_panel_tree->topLevelItem(i);
		FigurePanel p;
		p.kind = FigurePanelKind(item->data(0, KindRole).toInt());
		p.channel = item->data(0, ChannelRole).toInt();
		p.visible = item->checkState(0) == Qt::Checked;
		p.weight = item->data(0, WeightRole).toDouble();
		p.auto_range = item->data(0, AutoRangeRole).toBool();
		p.y_min = item->data(0, YMinRole).toDouble();
		p.y_max = item->data(0, YMaxRole).toDouble();
		p.pulses = item->data(0, PulsesRole).toBool();
		p.formants = item->data(0, FormantsRole).toBool();
		p.pitch_overlay = item->data(0, OverlayRole).toBool();
		p.pitch_scale = PitchScale(item->data(0, ScaleRole).toInt());
		p.pitch_dots = item->data(0, DotsRole).toBool();
		m_spec.panels.push_back(p);
	}

	m_spec.layers.clear();
	if (m_layer_tree)
	{
		for (int i = 0; i < m_layer_tree->topLevelItemCount(); i++)
		{
			auto *item = m_layer_tree->topLevelItem(i);
			FigureLayer t;
			t.index = item->data(0, LayerRole).toLongLong();
			t.visible = item->checkState(0) == Qt::Checked;
			t.project = item->checkState(1) == Qt::Checked;
			m_spec.layers.push_back(t);
		}
		m_spec.layer_height = m_layer_height_spin->value();
		m_spec.layer_names = m_layer_names_check->isChecked();
		int style = m_anchor_style_combo->currentIndex();
		m_spec.anchor_style = (style == 1) ? Qt::DotLine : (style == 2) ? Qt::SolidLine : Qt::DashLine;
		m_spec.anchor_width = m_anchor_width_spin->value();
		m_spec.continuous_anchors = m_continuous_check->isChecked();
		m_spec.project_anchors = m_project_check->isChecked();
	}

	// ── Style ──
	m_spec.inches = m_unit_combo->currentIndex() == 1;
	m_spec.width_cm = toCm(m_width_spin->value());
	m_spec.height_cm = toCm(m_height_spin->value());
	m_spec.font_family = m_font_combo->currentFont().family();
	if (m_spec.font_family == SignalFigureSpec::defaultFontFamily())
		m_spec.font_family.clear();
	m_spec.font_size = m_font_size_spin->value();
	m_spec.dpi = m_dpi_spin->value();
	m_spec.colour = m_colour_check->isChecked();
	m_spec.title = m_title_edit->text().trimmed();

	refreshLayers();
	requestData();
	m_preview->update();
	updateButtons();
}

void SignalFigureDialog::requestData()
{
	// Nothing to do if this data is already there, or on its way.
	if (m_has_request && sameFigureData(m_spec, m_requested_spec))
		return;
	m_requested_spec = m_spec;
	m_has_request = true;

	// Data computed for another size can stand in while the new data is computed; otherwise show placeholders.
	if (!sameFigureData(m_spec, m_data_spec, false) || m_data.panels.empty())
	{
		m_data.panels = pendingFigurePanels(m_spec, m_settings, m_sound->sample_rate() / 2.0);
		m_data_spec = m_spec;
	}
	// Results of earlier requests are now of no use.
	m_generation++;
	m_data_pending = true;
	m_debounce->start();
}

void SignalFigureDialog::analysisSettingsChanged()
{
	m_settings = FigureAnalysisSettings::fromSettings(*m_sound);
	m_data.panels.clear();
	m_has_request = false;
	requestData();
	m_preview->update();
	updateButtons();
}

void SignalFigureDialog::refreshLayers()
{
	if (m_annot)
		m_data.layers = extractFigureLayers(*m_annot, m_spec);
	else
		m_data.layers.clear();
}

void SignalFigureDialog::changeEvent(QEvent *event)
{
	// The annotation may have been edited in the view in the meantime.
	if (event->type() == QEvent::ActivationChange && isActiveWindow() && m_preview)
	{
		refreshLayers();
		m_preview->update();
	}
	QDialog::changeEvent(event);
}

void SignalFigureDialog::updateButtons()
{
	if (m_range_combo)
	{
		bool has_selection = m_model && m_model->hasSpanSelection();
		auto *model = qobject_cast<QStandardItemModel *>(m_range_combo->model());
		if (model && model->item(int(RangeMode::Selection)))
			model->item(int(RangeMode::Selection))->setEnabled(has_selection);
	}

	const bool valid = m_spec.t2 > m_spec.t1 && (m_spec.visiblePanelCount() + m_spec.visibleLayerCount()) > 0;
	const bool ready = valid && !m_data_pending;
	m_save_button->setEnabled(ready);
	m_copy_button->setEnabled(ready);

	QString size = m_spec.inches
		? tr("%1 × %2 in").arg(m_spec.width_cm / CM_PER_INCH, 0, 'f', 2).arg(m_spec.height_cm / CM_PER_INCH, 0, 'f', 2)
		: tr("%1 × %2 cm").arg(m_spec.width_cm, 0, 'f', 1).arg(m_spec.height_cm, 0, 'f', 1);
	if (!valid)
		m_status->setText(m_spec.t2 > m_spec.t1 ? tr("Choose at least one panel or layer") : tr("Empty time range"));
	else if (m_data_pending)
		m_status->setText(tr("Computing..."));
	else
		m_status->setText(tr("%1, preview at %2%").arg(size).arg(int(std::round(m_preview->zoom() * 100))));
}

void SignalFigureDialog::onSave()
{
	// The format used last time is offered first.
	QString last;
	try { auto s = Settings::get_string("figure", "format"); last = QString::fromUtf8(s.data(), (int) s.size()); }
	catch (...) {}

	auto formats = availableFigureFormats();
	FigureFormat first = FigureFormat::Pdf;
	if (!last.isEmpty())
		figureFormatFromPath(QStringLiteral("x.") + last, first);
	QStringList filters{figureFormatFilter(first)};
	for (auto f : formats)
		if (f != first) filters << figureFormatFilter(f);

	QString ext = last.isEmpty() ? QStringLiteral("pdf") : last;
	QString path = getSaveFileName(this, tr("Save figure"), filters.join(QStringLiteral(";;")),
	                               m_base_name + QLatin1Char('.') + ext);
	if (path.isEmpty())
		return;

	FigureFormat format;
	if (!figureFormatFromPath(path, format))
	{
		format = first;
		path += QLatin1Char('.') + ext;
	}
	if (!formats.contains(format))
	{
		QMessageBox::critical(this, tr("Save figure"), tr("This format is not supported on this system."));
		return;
	}

	QString error;
	if (!saveSignalFigure(path, format, m_spec, m_data, &error))
	{
		QMessageBox::critical(this, tr("Save figure"), error);
		return;
	}

	m_spec.saveStyle();
	auto suffix = QFileInfo(path).suffix().toLower();
	auto bytes = suffix.toUtf8();
	Settings::set_value(String("figure"), String("format"), String(bytes.constData(), bytes.size()));
	m_status->setText(tr("Saved %1").arg(QFileInfo(path).fileName()));
}

void SignalFigureDialog::onCopy()
{
	QApplication::clipboard()->setMimeData(signalFigureMimeData(m_spec, m_data));
	m_spec.saveStyle();
	m_status->setText(tr("Figure copied to the clipboard"));
}

} // namespace phonometrica
