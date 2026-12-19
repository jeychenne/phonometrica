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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QScrollBar>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QGuiApplication>
#include <cmath>
#include <limits>
#include <QMessageBox>
#include <QLabel>
#include <QStatusBar>
#include <QMainWindow>
#include <QFileInfo>
#include <QToolButton>
#include <QMenu>
#include <QActionGroup>
#include <QStyle>
#include <QPushButton>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QApplication>
#include <phon/gui/sound_view.hpp>
#include <phon/gui/playback_speed.hpp>
#include <QActionGroup>
#include <QStyle>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/spectrum_view.hpp>
#include <phon/application/spectral_moments.hpp>
#include <phon/gui/time_axis_widget.hpp>
#include <phon/gui/y_axis_widget.hpp>
#include <phon/gui/waveform_widget.hpp>
#include <phon/gui/spectrogram_widget.hpp>
#include <phon/gui/intensity_widget.hpp>
#include <phon/gui/pitch_widget.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/wave_bar.hpp>
#include <phon/gui/time_readout.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/application/audio_player.hpp>
#include <phon/application/settings.hpp>
#include <phon/analysis/voice_quality.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/signal_figure_dialog.hpp>
#include <phon/gui/process_sound_dialog.hpp>
#include <phon/gui/anonymize_dialog.hpp>

// Filled glyphs: they sit on the round accent Play button.
static constexpr const char *PLAY_ICON = ":/icons/play-filled.svg";
static constexpr const char *PAUSE_ICON = ":/icons/pause-filled.svg";
static constexpr const char *PLAY_SEL_ICON = ":/icons/play-selection.svg";
static constexpr const char *PAUSE_SEL_ICON = ":/icons/pause-selection.svg";

namespace phonometrica {

// Private helper: shared initialization code for both constructors.
static void initSoundViewCore(SoundView *self, const Handle<Sound> &sound, double duration, TimeModel *&model,
	std::unique_ptr<AudioPlayer> &player, QTimer *&timer)
{
	// Without a sound (an annotation not bound to one), the time axis spans `duration` and nothing can be played.
	if (sound)
	{
		sound->open();
		model = new TimeModel(sound->duration(), self);
		player = std::make_unique<AudioPlayer>(sound);
	}
	else
	{
		model = new TimeModel(duration, self);
	}
	timer = new QTimer(self);
	timer->setInterval(33); // ~30 FPS
}

SoundView::SoundView(const Handle<Sound> &sound, QWidget *parent) :
	View(parent), m_sound(sound)
{
	initSoundViewCore(this, m_sound, 0, m_model, m_player, m_playback_timer);
	connect(m_playback_timer, &QTimer::timeout, this, &SoundView::onPlaybackTick);
	initialize();
}

SoundView::SoundView(const Handle<Sound> &sound, DeferInit, QWidget *parent) :
	SoundView(sound, 0, Deferred, parent)
{
}

SoundView::SoundView(const Handle<Sound> &sound, double duration, DeferInit, QWidget *parent) :
	View(parent), m_sound(sound)
{
	initSoundViewCore(this, m_sound, duration, m_model, m_player, m_playback_timer);
	connect(m_playback_timer, &QTimer::timeout, this, &SoundView::onPlaybackTick);
	// initialize() will be called by the subclass.
}

namespace {

// Whether the key that zooms with the wheel is held. Ctrl normally shows in the event's modifiers, but some keyboard
// layouts give the physical Right Ctrl key another role: the Canadian Multilingual layout (ca(multix)), for instance,
// makes it the "level 5" shift key, which the system then never reports as Ctrl. That key is tracked here from its own
// key events. (On macOS, Qt reports Cmd as Ctrl: Cmd+wheel zooms.)
class ZoomKeyTracker final : public QObject
{
public:

	static ZoomKeyTracker &instance()
	{
		static auto *tracker = new ZoomKeyTracker(qApp);
		return *tracker;
	}

	bool held() const { return m_right_ctrl_down; }

protected:

	bool eventFilter(QObject *, QEvent *event) override
	{
		switch (event->type())
		{
			case QEvent::KeyPress:
			case QEvent::KeyRelease:
			{
				auto *key = static_cast<QKeyEvent *>(event);
				if (isRightCtrl(key))
					m_right_ctrl_down = (event->type() == QEvent::KeyPress);
				break;
			}
			case QEvent::ApplicationStateChange:
				// The release is missed when the window loses the keyboard while the key is down.
				if (QGuiApplication::applicationState() != Qt::ApplicationActive)
					m_right_ctrl_down = false;
				break;
			default:
				break;
		}
		return false;
	}

private:

	explicit ZoomKeyTracker(QObject *parent) : QObject(parent) { qApp->installEventFilter(this); }

	static bool isRightCtrl(const QKeyEvent *key)
	{
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
		// XKB: the key's keysym when the layout turned it into the level-5 shift, or the key itself (evdev code 97,
		// reported as XKB keycode 97 + 8), whatever symbol the layout gives it.
		constexpr quint32 XK_ISO_Level5_Shift = 0xfe11;
		constexpr quint32 RIGHT_CTRL_KEYCODE = 105;
		return key->nativeVirtualKey() == XK_ISO_Level5_Shift || key->nativeScanCode() == RIGHT_CTRL_KEYCODE;
#else
		Q_UNUSED(key);
		return false;
#endif
	}

	bool m_right_ctrl_down = false;
};

} // namespace

void SoundView::initialize()
{
	setupUi();

	// Ctrl+wheel zooms wherever the pointer is in the view. The plots handle the plain wheel (panning) themselves, but
	// zooming is caught here first, before any child, so that it behaves the same over every part of the view.
	qApp->installEventFilter(this);
	ZoomKeyTracker::instance();

	// Read visibility preferences from settings.
	try {
		m_show_waveform = Settings::get_boolean("sound_plots", "waveform");
	}
	catch (...) {
		m_show_waveform = true;
	}
	try {
		m_show_spectrogram = Settings::get_boolean("sound_plots", "spectrogram");
	}
	catch (...) {
		m_show_spectrogram = false;
	}
	try {
		m_show_intensity = Settings::get_boolean("sound_plots", "intensity");
	}
	catch (...) {
		m_show_intensity = false;
	}
	try {
		m_show_pitch = Settings::get_boolean("sound_plots", "pitch");
	}
	catch (...) {
		m_show_pitch = false;
	}
	try {
		m_pitch_overlay = Settings::get_boolean("sound_plots", "pitch_overlay");
	}
	catch (...) {
		m_pitch_overlay = false;
	}
	try {
		m_show_formants = Settings::get_boolean("sound_plots", "formants");
	}
	catch (...) {
		m_show_formants = false;
	}
	try {
		m_show_glottal_pulses = Settings::get_boolean("sound_plots", "glottal_pulses");
	}
	catch (...) {
		m_show_glottal_pulses = false;
	}

	// All channels visible by default, average hidden.
	for (int i = 1; m_sound && i <= m_sound->nchannel(); i++)
		m_visible_channels.push_back(i);

	// Hide the average waveform initially.
	if (!m_waveforms.empty())
		m_waveforms[0]->setVisible(false);

	// Apply initial plot visibility.
	updatePlotVisibility();

	// Sync the menu checkboxes with the actual state.
	if (m_show_wave_action)
		m_show_wave_action->setChecked(m_show_waveform);
	if (m_show_spectrogram_action)
		m_show_spectrogram_action->setChecked(m_show_spectrogram);
	if (m_show_intensity_action)
		m_show_intensity_action->setChecked(m_show_intensity);
	if (m_show_pitch_action)
		m_show_pitch_action->setChecked(m_show_pitch);
	if (m_pitch_overlay_action && m_pitch_overlay)
		m_pitch_overlay_action->setChecked(true);
	if (m_show_formants_action)
		m_show_formants_action->setChecked(m_show_formants);
	if (m_show_glottal_pulses_action)
		m_show_glottal_pulses_action->setChecked(m_show_glottal_pulses);

	// Mouse tracking is on unless it was switched off.
	bool track_mouse = true;
	try {
		track_mouse = Settings::get_boolean("enable_mouse_tracking");
	}
	catch (...) {
	}
	if (m_track_mouse_action && m_sound)
		m_track_mouse_action->setChecked(track_mouse);

	// Set initial viewport after all widgets are connected.
	// Show the first 10 seconds (or the whole file if shorter).
	double initial_end = std::min(10.0, m_model->duration());
	m_model->setViewport(0, initial_end);

	updateStatusText();
}

SoundView::~SoundView()
{
	stopPlayback();
}

bool SoundView::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() != QEvent::Wheel || !isVisible())
		return false;
	auto *widget = qobject_cast<QWidget *>(watched);
	if (!widget || (widget != this && !isAncestorOf(widget)))
		return false;

	// Either Ctrl key (Cmd on macOS). The platform is asked as well as the event, in case the event's modifiers miss
	// it, and the Right Ctrl key is also tracked on its own (see ZoomKeyTracker).
	auto *wheel = static_cast<QWheelEvent *>(event);
	bool ctrl = (wheel->modifiers() & Qt::ControlModifier) ||
	            (QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) ||
	            ZoomKeyTracker::instance().held();
	int delta = wheel->angleDelta().y();
	if (!ctrl || delta == 0)
		return false;

	// Zoom around the time under the pointer when it is over the plots' time span, else around the window's middle
	// (e.g. over the overview, whose x axis is the whole file).
	double t = (m_model->windowStart() + m_model->windowEnd()) / 2;
	bool over_overview = m_wavebar && (widget == m_wavebar || m_wavebar->isAncestorOf(widget));
	if (m_time_axis && !over_overview)
	{
		double x = m_time_axis->mapFromGlobal(wheel->globalPosition()).x();
		if (x >= 0 && x <= m_time_axis->width() && m_time_axis->width() > 0)
			t = m_model->windowStart() + x / m_time_axis->width() * m_model->windowDuration();
	}

	// Scrolling down zooms in, scrolling up zooms out. One notch of a wheel (120) zooms by a factor of about 1.4; the
	// small steps of smooth-scrolling wheels and touchpads zoom in proportion.
	m_model->zoomAround(t, std::pow(2.0, delta / 240.0));
	return true;
}

void SoundView::setupUi()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	createToolBar();
	layout->addWidget(m_toolbar);

	// Middle section: Y axis | plot column (time axis + waveforms + annotation layers).
	auto *mid_layout = new QHBoxLayout;
	mid_layout->setContentsMargins(0, 0, 0, 0);
	mid_layout->setSpacing(0);

	m_y_axis = new YAxisWidget(m_model, this);
	mid_layout->addWidget(m_y_axis);

	auto *plot_layout = new QVBoxLayout;
	plot_layout->setContentsMargins(0, 0, 0, 0);
	plot_layout->setSpacing(0);

	// Time axis: shows viewport boundaries and selection times.
	m_time_axis = new TimeAxisWidget(m_model, this);
	m_time_axis->setPlayable(hasSound());
	connect(m_time_axis, &TimeAxisWidget::selectionBandClicked, this, &SoundView::onSelectionBandClicked);
	plot_layout->addWidget(m_time_axis);
	m_y_axis->setTimeAxis(m_time_axis);

	// Waveforms
	createWaveforms(plot_layout);

	// Spectrograms (one per channel, hidden by default).
	createSpectrograms(plot_layout);

	// Pitch tracks (one per channel, hidden by default).
	createPitchTracks(plot_layout);

	// Intensity tracks (one per channel, hidden by default).
	createIntensityTracks(plot_layout);

	// Register all waveforms with the Y axis (hidden ones are skipped during paint).
	for (auto *wf : m_waveforms)
		m_y_axis->addWaveform(wf);

	// Register all spectrograms with the Y axis.
	for (auto *sg : m_spectrograms)
		m_y_axis->addSpectrogram(sg);

	// Register all pitch tracks with the Y axis.
	for (auto *pw : m_pitches)
		m_y_axis->addPitch(pw);

	// Register all intensity tracks with the Y axis.
	for (auto *iw : m_intensities)
		m_y_axis->addIntensity(iw);

	// Hook for annotation layers (subclass override).
	addAnnotationLayers(plot_layout);

	// Without plots to fill the height, the ruler and the layers stay at the top.
	if (!m_sound)
		plot_layout->addStretch(1);

	mid_layout->addLayout(plot_layout, 1);

	// Wrap the mid section (Y axis + plots + layers) in a scroll area so that the
	// view can shrink when the user resizes the bottom dock panel. Without this,
	// the accumulated minimum heights of all fixed-size sub-widgets (toolbar, time axis,
	// waveforms, annotation layers, zoom, wavebar) prevent the central widget from
	// shrinking and the dock divider gets stuck.
	auto *mid_container = new QWidget(this);
	mid_container->setLayout(mid_layout);

	m_scroll_area = new QScrollArea(this);
	m_scroll_area->setWidget(mid_container);
	m_scroll_area->setWidgetResizable(true);
	m_scroll_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_scroll_area->setFrameShape(QFrame::NoFrame);

	// Overview of the whole file, between the toolbar and the plots. It has its own cell in the Y-axis gutter so
	// that its time axis lines up with the plots below: the visible window is then the box right above them.
	auto *overview_row = new QHBoxLayout;
	overview_row->setContentsMargins(0, 0, 0, 0);
	overview_row->setSpacing(0);

	// Without a sound there is no overview: a strip says so instead, and offers to bind a sound file.
	if (!m_sound)
	{
		layout->addWidget(createNoSoundBar());
		// A scroll bar takes the place of the overview to move through the annotation, lined up with the time axis.
		overview_row->addSpacing(m_y_axis->minimumWidth());
		overview_row->addWidget(createTimeScrollBar(), 1);
		layout->addLayout(overview_row);
		layout->addWidget(m_scroll_area, 1);
		connect(m_model, &TimeModel::selectionChanged, this, &SoundView::onSelectionChanged);
		connect(m_model, &TimeModel::selectionCleared, this, &SoundView::onSelectionCleared);
		connect(m_model, &TimeModel::viewportChanged, this, &SoundView::onViewportChanged);
		setFocusPolicy(Qt::StrongFocus);
		return;
	}

	auto *overview_label = new QLabel(tr("Overview"), this);
	overview_label->setObjectName(QStringLiteral("overviewGutter"));
	overview_label->setFont(SignalPainter::labelFont());
	overview_label->setFixedWidth(m_y_axis->minimumWidth());
	overview_row->addWidget(overview_label);

	m_wavebar = new WaveBar(m_model, m_sound, this);
	overview_row->addWidget(m_wavebar, 1);

	// When the plots scroll vertically, their scroll bar takes width on the right: reserve the same width here so
	// that both time axes stay aligned.
	auto *scrollbar_spacer = new QWidget(this);
	scrollbar_spacer->setFixedWidth(0);
	overview_row->addWidget(scrollbar_spacer);
	auto *vbar = m_scroll_area->verticalScrollBar();
	connect(vbar, &QScrollBar::rangeChanged, scrollbar_spacer, [scrollbar_spacer, vbar](int min, int max) {
		scrollbar_spacer->setFixedWidth(max > min ? vbar->sizeHint().width() : 0);
	});

	layout->addLayout(overview_row);
	layout->addWidget(m_scroll_area, 1);

	// Set global magnitude on all waveforms.
	double mag = m_wavebar ? m_wavebar->globalMagnitude() : 1.0;
	for (auto *wf : m_waveforms)
		wf->setGlobalMagnitude(mag);


	// Connect model signals for UI updates.
	connect(m_model, &TimeModel::selectionChanged, this, &SoundView::onSelectionChanged);
	connect(m_model, &TimeModel::selectionCleared, this, &SoundView::onSelectionCleared);
	connect(m_model, &TimeModel::viewportChanged, this, &SoundView::onViewportChanged);

	setFocusPolicy(Qt::StrongFocus);
}

void SoundView::createToolBar()
{
	// Layout:
	//   transport | time readout | navigation and zoom | [edit tools] ··· Display ▾  Measure ▾ | [annotation] | ⋯  ?
	m_toolbar = new QToolBar(this);
	ToolbarKit::setupViewToolbar(m_toolbar);

	auto addGap = [this](int width) {
		auto *gap = new QWidget(m_toolbar);
		gap->setFixedWidth(width);
		m_toolbar->addWidget(gap);
	};

	// Toolbar button with a label and a drop-down menu.
	auto addMenuButton = [this](const QString &icon, const QString &text, const QString &tooltip, QMenu *menu) {
		auto *button = new QToolButton(m_toolbar);
		button->setIcon(Theme::icon(icon));
		button->setText(text);
		button->setToolTip(tooltip);
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		button->setPopupMode(QToolButton::InstantPopup);
		button->setIconSize(QSize(16, 16));
		button->setProperty("labelled", true);
		button->setMenu(menu);
		m_toolbar->addWidget(button);
		return button;
	};

	addLeadingActions(m_toolbar);

	// ── Transport ─────────────────────────────────────
	m_play_action = m_toolbar->addAction(Theme::icon(PLAY_ICON, ThemeRole::OnAccent), tr("Play current window"));
	connect(m_play_action, &QAction::triggered, this, &SoundView::onPlayWindow);
	m_play_action->setProperty("paletteIcon", QVariant::fromValue(Theme::icon(":/icons/play.svg")));
	if (auto *play_button = qobject_cast<QToolButton *>(m_toolbar->widgetForAction(m_play_action)))
	{
		// A circle: fixed square size, radius half of it in the stylesheet (QToolButton#playButton).
		play_button->setObjectName(QStringLiteral("playButton"));
		play_button->setFixedSize(34, 34);
		play_button->setIconSize(QSize(16, 16));
	}

	m_play_sel_action = m_toolbar->addAction(Theme::icon(PLAY_SEL_ICON), tr("Play selection"));
	m_play_sel_action->setEnabled(false);
	connect(m_play_sel_action, &QAction::triggered, this, &SoundView::onPlaySelection);

	auto *stop_action = m_toolbar->addAction(Theme::icon(":/icons/square.svg"), tr("Stop playing"));
	connect(stop_action, &QAction::triggered, this, &SoundView::onStop);
	m_sound_actions << m_play_action << m_play_sel_action << stop_action;

	// Playback speed: the speed on a compact button (0.75×), tinted when it is not normal so that a slowed-down
	// playback is never a surprise; its menu lists the speeds, and Slower and Faster have shortcuts for transcribing
	// without leaving the keyboard. The speed is shared by all views (PlaybackSpeed).
	{
		auto *menu = new QMenu(this);
		menu->setToolTipsVisible(true);
		auto *group = new QActionGroup(menu);
		for (double speed : PlaybackSpeed::steps())
		{
			auto text = PlaybackSpeed::percent(speed);
			if (speed == 1.0)
				text = tr("%1 (normal)").arg(text);
			auto *action = menu->addAction(text);
			action->setCheckable(true);
			action->setData(speed);
			group->addAction(action);
			connect(action, &QAction::triggered, this, [speed]() { PlaybackSpeed::instance().set(speed); });
			m_speed_actions << action;
		}
		menu->addSeparator();
		auto *slower = menu->addAction(tr("Slower"));
		slower->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
		connect(slower, &QAction::triggered, this, []() { PlaybackSpeed::instance().slower(); });
		auto *faster = menu->addAction(tr("Faster"));
		faster->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
		connect(faster, &QAction::triggered, this, []() { PlaybackSpeed::instance().faster(); });

		m_speed_button = new QToolButton(m_toolbar);
		m_speed_button->setObjectName(QStringLiteral("speedButton"));
		m_speed_button->setPopupMode(QToolButton::InstantPopup);
		m_speed_button->setToolButtonStyle(Qt::ToolButtonTextOnly);
		m_speed_button->setFont(SignalPainter::monoFont(12));
		m_speed_button->setFixedHeight(30);
		// As wide as the widest speed, so that the toolbar does not move when the speed changes.
		{
			QFontMetrics metrics(m_speed_button->font());
			int width = 0;
			for (double speed : PlaybackSpeed::steps())
				width = std::max(width, metrics.horizontalAdvance(PlaybackSpeed::label(speed)));
			m_speed_button->setFixedWidth(width + 16);
		}
		m_speed_button->setMenu(menu);
		// The command palette lists the speeds under this name.
		m_speed_button->setProperty("paletteContext", tr("Playback speed"));
		m_toolbar->addWidget(m_speed_button);
		m_sound_widgets << m_speed_button;
		m_sound_actions << slower << faster;

		connect(&PlaybackSpeed::instance(), &PlaybackSpeed::changed, this, &SoundView::updateSpeedControl);
		updateSpeedControl();
	}

	addGap(10);

	// ── Time readout ──────────────────────────────────
	m_toolbar->addWidget(new TimeReadout(m_model, m_toolbar));

	addGap(10);

	// ── Navigation and zoom ───────────────────────────
	auto *back_action = m_toolbar->addAction(Theme::icon(":/icons/arrow-left.svg"), tr("Shift window backward"));
	connect(back_action, &QAction::triggered, this, &SoundView::onMoveBackward);

	auto *fwd_action = m_toolbar->addAction(Theme::icon(":/icons/arrow-right.svg"), tr("Shift window forward"));
	connect(fwd_action, &QAction::triggered, this, &SoundView::onMoveForward);

	auto *zoom_out_action = m_toolbar->addAction(Theme::icon(":/icons/zoom-out.svg"), tr("Zoom out"));
	connect(zoom_out_action, &QAction::triggered, this, &SoundView::onZoomOut);

	auto *zoom_in_action = m_toolbar->addAction(Theme::icon(":/icons/zoom-in.svg"), tr("Zoom in"));
	connect(zoom_in_action, &QAction::triggered, this, &SoundView::onZoomIn);

	m_zoom_sel_action = m_toolbar->addAction(Theme::icon(":/icons/zoom-selection.svg"), tr("Zoom to selection"));
	m_zoom_sel_action->setEnabled(false);
	connect(m_zoom_sel_action, &QAction::triggered, this, &SoundView::onZoomToSelection);

	auto *view_all_action = m_toolbar->addAction(Theme::icon(":/icons/zoom-all.svg"), tr("View whole file"));
	connect(view_all_action, &QAction::triggered, this, &SoundView::onViewAll);

	// ── Edit tools (annotation views) ─────────────────
	addEditTools(m_toolbar);

	auto *spacer = new QWidget(m_toolbar);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	m_toolbar->addWidget(spacer);

	// ── Mouse tracking: a crosshair under the pointer ─
	// With the time and, next to the Y axis, the value at the pointer's height. A button rather than a menu entry, so
	// that it shows whether tracking is on; the choice is remembered (setting "enable_mouse_tracking").
	m_track_mouse_action = m_toolbar->addAction(Theme::icon(":/icons/crosshair.svg"), tr("Track mouse position"));
	m_track_mouse_action->setToolTip(tr("Track mouse position: show the time and the value under the pointer in "
	                                    "the plots"));
	m_track_mouse_action->setCheckable(true);
	m_track_mouse_action->setChecked(false);
	connect(m_track_mouse_action, &QAction::toggled, this, &SoundView::onToggleMouseTracking);
	m_sound_actions << m_track_mouse_action;

	addGap(4);

	// ── Display menu: what is shown, and how ──────────
	auto *views_menu = new QMenu(this);

	auto show_wave_label = (!m_sound || m_sound->is_mono()) ? tr("Waveform") : tr("Waveforms");
	m_show_wave_action = views_menu->addAction(show_wave_label);
	m_show_wave_action->setCheckable(true);
	m_show_wave_action->setChecked(true);
	connect(m_show_wave_action, &QAction::toggled, this, &SoundView::onToggleWaveform);

	m_show_spectrogram_action = views_menu->addAction(tr("Spectrogram"));
	m_show_spectrogram_action->setCheckable(true);
	m_show_spectrogram_action->setChecked(false);
	connect(m_show_spectrogram_action, &QAction::toggled, this, &SoundView::onToggleSpectrogram);

	m_show_formants_action = views_menu->addAction(tr("Formants"));
	m_show_formants_action->setCheckable(true);
	m_show_formants_action->setChecked(false);
	connect(m_show_formants_action, &QAction::toggled, this, &SoundView::onToggleFormants);

	m_show_pitch_action = views_menu->addAction(tr("Pitch"));
	m_show_pitch_action->setCheckable(true);
	m_show_pitch_action->setChecked(false);
	connect(m_show_pitch_action, &QAction::toggled, this, &SoundView::onTogglePitch);

	m_show_intensity_action = views_menu->addAction(tr("Intensity"));
	m_show_intensity_action->setCheckable(true);
	m_show_intensity_action->setChecked(false);
	connect(m_show_intensity_action, &QAction::toggled, this, &SoundView::onToggleIntensity);

	m_show_glottal_pulses_action = views_menu->addAction(tr("Glottal pulses"));
	m_show_glottal_pulses_action->setCheckable(true);
	m_show_glottal_pulses_action->setChecked(false);
	connect(m_show_glottal_pulses_action, &QAction::toggled, this, &SoundView::onToggleGlottalPulses);

	views_menu->addSeparator();

	// Waveform scaling.
	auto *scaling_menu = views_menu->addMenu(tr("Waveform scaling"));
	auto *scaling_group = new QActionGroup(this);
	scaling_group->setExclusive(true);

	auto *local_action = scaling_menu->addAction(tr("Local scaling"));
	local_action->setCheckable(true);
	local_action->setChecked(true);
	local_action->setData(static_cast<int>(Scaling::Local));
	scaling_group->addAction(local_action);

	auto *global_action = scaling_menu->addAction(tr("Global scaling"));
	global_action->setCheckable(true);
	global_action->setData(static_cast<int>(Scaling::Global));
	scaling_group->addAction(global_action);

	auto *fixed_action = scaling_menu->addAction(tr("Fixed (-1..+1)"));
	fixed_action->setCheckable(true);
	fixed_action->setData(static_cast<int>(Scaling::Fixed));
	scaling_group->addAction(fixed_action);

	connect(scaling_group, &QActionGroup::triggered, this, &SoundView::onScalingChanged);

	// Where the pitch is drawn when it is shown: in its own track, or over the spectrogram.
	auto *pitch_menu = views_menu->addMenu(tr("Pitch placement"));
	pitch_menu->setToolTipsVisible(true);
	auto *pitch_group = new QActionGroup(this);
	pitch_group->setExclusive(true);

	m_pitch_track_action = pitch_menu->addAction(tr("Separate track"));
	m_pitch_track_action->setCheckable(true);
	m_pitch_track_action->setChecked(true);
	m_pitch_track_action->setToolTip(tr("Draw the pitch in a track of its own, below the spectrogram"));
	pitch_group->addAction(m_pitch_track_action);

	m_pitch_overlay_action = pitch_menu->addAction(tr("Over the spectrogram"));
	m_pitch_overlay_action->setCheckable(true);
	m_pitch_overlay_action->setToolTip(tr("Draw the pitch over the spectrogram, on its own scale (in a separate "
	                                      "track while the spectrogram is hidden)"));
	pitch_group->addAction(m_pitch_overlay_action);

	connect(pitch_group, &QActionGroup::triggered, this, &SoundView::onPitchPlacementChanged);

	// Channels.
	auto *channel_menu = views_menu->addMenu(tr("Channels"));
	auto *channel_group = new QActionGroup(this);
	channel_group->setExclusive(false);

	auto *avg_action = channel_menu->addAction(tr("Average channels"));
	avg_action->setCheckable(true);
	avg_action->setChecked(false);
	avg_action->setData(0);
	channel_group->addAction(avg_action);

	// For mono files, averaging is meaningless: disable the action.
	if (!m_sound || m_sound->is_mono())
		avg_action->setEnabled(false);

	channel_menu->addSeparator();

	for (int c = 1; m_sound && c <= m_sound->nchannel(); c++)
	{
		auto *ch_action = channel_menu->addAction(tr("Channel %1").arg(c));
		ch_action->setCheckable(true);
		ch_action->setChecked(true);
		ch_action->setData(c);
		channel_group->addAction(ch_action);
	}

	connect(channel_group, &QActionGroup::triggered, this, &SoundView::onChannelAction);

	// Let subclasses (AnnotationView) add their entries.
	addDisplayMenuEntries(views_menu);

	views_menu->addSeparator();

	// The analysis settings live in the inspector's Signal tab. The menu entry shows it; the palette also finds one
	// command per section.
	auto *signal_settings_action = views_menu->addAction(Theme::icon(QStringLiteral(":/icons/sliders-horizontal.svg")),
	                                                     tr("Signal settings..."));
	signal_settings_action->setToolTip(tr("Show the spectrogram, pitch, formant and intensity settings in the inspector"));
	connect(signal_settings_action, &QAction::triggered, this, [this]() {
		emit signalSettingsRequested(InspectorPanel::AllSignalSettings);
	});

	auto addSectionCommand = [this](const QString &text, int section) {
		auto *action = new QAction(text, this);
		connect(action, &QAction::triggered, this, [this, section]() { emit signalSettingsRequested(section); });
		addAction(action);
		m_sound_actions << action;
	};
	addSectionCommand(tr("Spectrogram settings"), InspectorPanel::SpectrogramSection);
	addSectionCommand(tr("Pitch settings"), InspectorPanel::PitchSection);
	addSectionCommand(tr("Formant settings"), InspectorPanel::FormantSection);
	addSectionCommand(tr("Intensity settings"), InspectorPanel::IntensitySection);

	m_sound_widgets << addMenuButton(QStringLiteral(":/icons/display.svg"), tr("Display"),
	                                 tr("Choose what to show and how"), views_menu);
	m_sound_actions << views_menu->actions();

	addGap(4);

	// ── Measure menu: measurements at the cursor or over the selection ──
	auto *measure_menu = new QMenu(this);

	// Actions with a shortcut are also added to the view so the shortcut works without opening the menu.
	auto addMeasure = [this, measure_menu](const QString &text, const QKeySequence &shortcut) {
		auto *action = measure_menu->addAction(text);
		if (!shortcut.isEmpty())
		{
			action->setShortcut(shortcut);
			action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
			addAction(action);
		}
		return action;
	};

	connect(addMeasure(tr("View FFT spectrum"), QKeySequence(Qt::Key_F5)), &QAction::triggered, this,
		[this]() { onViewSpectralSlice(SpectrumDisplayMode::FFT); });
	connect(addMeasure(tr("View LPC spectrum"), QKeySequence()), &QAction::triggered, this,
		[this]() { onViewSpectralSlice(SpectrumDisplayMode::LPC); });
	connect(addMeasure(tr("View FFT && LPC spectrum"), QKeySequence(Qt::SHIFT | Qt::Key_F5)), &QAction::triggered,
		this, [this]() { onViewSpectralSlice(SpectrumDisplayMode::Both); });
	connect(addMeasure(tr("Get spectral shape"), QKeySequence()), &QAction::triggered, this,
		[this]() { onViewSpectralMoments(); });
	connect(addMeasure(tr("Get spectral level..."), QKeySequence()), &QAction::triggered, this,
		&SoundView::onGetSpectralLevel);

	measure_menu->addSeparator();
	connect(addMeasure(tr("Get formants"), QKeySequence(Qt::Key_F6)), &QAction::triggered,
		this, &SoundView::onGetFormants);
	connect(addMeasure(tr("Get mean formants"), QKeySequence(Qt::SHIFT | Qt::Key_F6)), &QAction::triggered,
		this, &SoundView::onGetMeanFormants);

	measure_menu->addSeparator();
	connect(addMeasure(tr("Get pitch"), QKeySequence(Qt::Key_F7)), &QAction::triggered,
		this, &SoundView::onGetPitch);
	connect(addMeasure(tr("Get mean pitch"), QKeySequence(Qt::SHIFT | Qt::Key_F7)), &QAction::triggered,
		this, &SoundView::onGetMeanPitch);

	measure_menu->addSeparator();
	connect(addMeasure(tr("Get intensity"), QKeySequence(Qt::Key_F8)), &QAction::triggered,
		this, &SoundView::onGetIntensity);
	connect(addMeasure(tr("Get mean intensity"), QKeySequence(Qt::SHIFT | Qt::Key_F8)), &QAction::triggered,
		this, &SoundView::onGetMeanIntensity);

	measure_menu->addSeparator();
	connect(addMeasure(tr("Get H1–H2"), QKeySequence()), &QAction::triggered,
		this, &SoundView::onGetH1H2);
	connect(addMeasure(tr("Get mean H1–H2"), QKeySequence()), &QAction::triggered,
		this, &SoundView::onGetMeanH1H2);
	connect(addMeasure(tr("Get voice report"), QKeySequence(Qt::Key_F9)), &QAction::triggered,
		this, &SoundView::onVoiceReport);

	m_sound_widgets << addMenuButton(QStringLiteral(":/icons/ruler.svg"), tr("Measure"),
	                                 tr("Measure at the cursor or over the selection"), measure_menu);
	m_sound_actions << measure_menu->actions();

	// ── Annotation actions (subclass hook) ────────────
	addAnnotationToolbar(m_toolbar);

	// ── More: less frequent commands ──────────────────
	auto *more_menu = new QMenu(this);

	auto *goto_action = more_menu->addAction(Theme::icon(":/icons/text-cursor.svg"), tr("Go to time..."));
	connect(goto_action, &QAction::triggered, this, &SoundView::onGoToTime);

	auto *sel_window_action = more_menu->addAction(Theme::icon(":/icons/select-window.svg"), tr("Select window"));
	connect(sel_window_action, &QAction::triggered, this, &SoundView::onSelectWindow);

	m_zero_crossing_action = more_menu->addAction(Theme::icon(":/icons/zero-crossing.svg"),
		tr("Move to nearest zero crossing"));
	m_zero_crossing_action->setToolTip(tr("Move the cursor to the nearest zero crossing, or both edges of the "
	                                      "selection to theirs (Ctrl+0)"));
	m_zero_crossing_action->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
	m_zero_crossing_action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	m_zero_crossing_action->setEnabled(false);
	addAction(m_zero_crossing_action);
	connect(m_zero_crossing_action, &QAction::triggered, this, &SoundView::onMoveToZeroCrossing);
	m_sound_actions << m_zero_crossing_action;

	more_menu->addSeparator();

	// Process sound: new files derived from the sound (the same commands as in Speech > Process sound).
	auto *process_menu = more_menu->addMenu(Theme::icon(QStringLiteral(":/icons/waves.svg")), tr("Process sound"));
	fillProcessMenu(process_menu, this, [this]() {
		return (m_sound && m_sound->has_path()) ? std::vector<Handle<Sound>>{ m_sound } : std::vector<Handle<Sound>>{};
	}, (m_sound && m_sound->is_mono()) ? tr("Not available: the sound is already mono") : QString());
	m_sound_actions << process_menu->menuAction() << process_menu->actions();

	// The same commands as in the Speech menu, for the sound of the view. The result is a new annotation.
	auto *silences_action = more_menu->addAction(Theme::icon(QStringLiteral(":/icons/brackets.svg")), tr("Find silences..."));
	silences_action->setToolTip(tr("Find the silences and the stretches of speech in this sound, as intervals in a new annotation"));
	connect(silences_action, &QAction::triggered, this, [this]() { emit findSilencesRequested(m_sound); });
	m_sound_actions << silences_action;

	auto *transcribe_action = more_menu->addAction(Theme::icon(QStringLiteral(":/icons/file-text.svg")), tr("Transcribe audio..."));
	transcribe_action->setToolTip(tr("Transcribe the speech in this sound to a new annotation"));
	connect(transcribe_action, &QAction::triggered, this, [this]() { emit transcribeRequested(m_sound); });
	m_sound_actions << transcribe_action;

	auto *anonymize_action = more_menu->addAction(Theme::icon(QStringLiteral(":/icons/eye-off.svg")), tr("Anonymize..."));
	anonymize_action->setToolTip(tr("Write a copy of the sound (and annotation) in which the selection, or the "
	                                "intervals with a given label, are silenced, bleeped or muffled"));
	connect(anonymize_action, &QAction::triggered, this, &SoundView::onAnonymize);
	m_sound_actions << anonymize_action;

	auto *figure_action = more_menu->addAction(Theme::icon(":/icons/image.svg"), tr("Export figure..."));
	figure_action->setToolTip(tr("Make a publication figure of the signal (and annotation): PDF, SVG, PNG or TIFF "
	                             "(Ctrl+Shift+E)"));
	figure_action->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E));
	figure_action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	addAction(figure_action);
	connect(figure_action, &QAction::triggered, this, &SoundView::onExportFigure);
	m_sound_actions << figure_action;


	auto *more_button = new QToolButton(m_toolbar);
	more_button->setIcon(Theme::icon(":/icons/ellipsis.svg"));
	more_button->setToolTip(tr("More commands"));
	more_button->setPopupMode(QToolButton::InstantPopup);
	more_button->setProperty("noMenuIndicator", true);
	more_button->setMenu(more_menu);
	m_toolbar->addWidget(more_button);

	auto *help_action = m_toolbar->addAction(Theme::icon(":/icons/circle-help.svg"), tr("Help"));
	connect(help_action, &QAction::triggered, this, [this]() {
		HelpBrowser::showPage(helpAnchor(), this);
	});

	if (!m_sound)
		disableSoundCommands();
}

void SoundView::disableSoundCommands()
{
	// Disabled commands keep a tooltip that says why (Qt shows tooltips on disabled buttons).
	QString reason = tr("Not available: no sound file is bound to this annotation");
	for (auto *action : m_sound_actions)
	{
		if (!action || action->isSeparator())
			continue;
		action->setEnabled(false);
		action->setToolTip(reason);
	}
	for (auto *widget : m_sound_widgets)
	{
		widget->setEnabled(false);
		widget->setToolTip(reason);
	}
}

QWidget *SoundView::createNoSoundBar()
{
	auto *bar = new QWidget(this);
	bar->setObjectName(QStringLiteral("noSoundBar"));
	bar->setAttribute(Qt::WA_StyledBackground);
	auto *row = new QHBoxLayout(bar);
	row->setContentsMargins(14, 7, 14, 7);
	row->setSpacing(10);

	auto *icon = new QLabel(bar);
	icon->setPixmap(Theme::icon(QStringLiteral(":/icons/unlink.svg"), ThemeRole::Emphasis).pixmap(16, 16));
	row->addWidget(icon);

	auto *text = new QLabel(tr("No sound file is bound to this annotation: only its layers are shown, and playback, "
	                           "plots and measurements are not available."), bar);
	text->setWordWrap(true);
	Theme::setTone(text, TextTone::Hint);
	row->addWidget(text, 1);

	auto *bind = new QPushButton(tr("Bind a sound file..."), bar);
	connect(bind, &QPushButton::clicked, this, &SoundView::bindSoundRequested);
	row->addWidget(bind);
	return bar;
}

QScrollBar *SoundView::createTimeScrollBar()
{
	// The bar works in fixed units over the whole duration: the handle is the visible window.
	static constexpr int UNITS = 1000000;
	auto *bar = new QScrollBar(Qt::Horizontal, this);
	bar->setObjectName(QStringLiteral("timeScrollBar"));
	bar->setToolTip(tr("Move through the annotation"));

	auto update = [this, bar]() {
		const double duration = m_model->duration();
		if (duration <= 0)
		{
			bar->setRange(0, 0);
			return;
		}
		const int page = std::clamp(int(std::lround(m_model->windowDuration() / duration * UNITS)), 1, UNITS);
		const QSignalBlocker block(bar);
		bar->setRange(0, UNITS - page);
		bar->setPageStep(page);
		bar->setSingleStep(std::max(1, page / 10));
		bar->setValue(int(std::lround(m_model->windowStart() / duration * UNITS)));
	};
	update();
	connect(m_model, &TimeModel::viewportChanged, bar, update);

	connect(bar, &QScrollBar::valueChanged, this, [this](int value) {
		const double start = double(value) / UNITS * m_model->duration();
		m_model->setViewport(start, start + m_model->windowDuration());
	});
	return bar;
}

QString SoundView::soundSummary() const
{
	if (!m_sound)
		return {};

	auto &path = m_sound->path();
	QString name = QFileInfo(QString::fromUtf8(path.data(), (int) path.size())).fileName();
	double khz = m_sound->sample_rate() / 1000.0;
	QString rate = tr("%1 kHz").arg(QString::number(khz, 'g', 4));
	int n = m_sound->nchannel();
	QString channels = n == 1 ? tr("mono") : (n == 2 ? tr("stereo") : tr("%1 channels").arg(n));
	QString duration = tr("%1 s").arg(m_sound->duration(), 0, 'f', 2);

	return QStringLiteral("%1 · %2 · %3 · %4").arg(name, rate, channels, duration);
}

SoundView::Measurement SoundView::measure(double t1, double t2) const
{
	constexpr double nan = std::numeric_limits<double>::quiet_NaN();
	Measurement m;
	m.pitch = nan;
	m.intensity = nan;
	m.point = (t2 <= t1);

	if (!m.point && t2 - t1 < 0.03)
	{
		double mid = (t1 + t2) / 2;
		t1 = std::max(0.0, mid - 0.015);
		t2 = mid + 0.015;
	}
	m.t1 = t1;
	m.t2 = m.point ? t1 : t2;
	// The channel the user is looking at: the average if it is shown, else the first visible channel.
	m.channel = m_show_average ? 0 : (m_visible_channels.empty() ? 1 : std::max(1, m_visible_channels.front()));
	if (!m_sound)
		return m;

	// Each measurement on its own: one failing leaves the others. At a point, the values are taken the same way as
	// by "Get pitch/formants/intensity" (F6-F8); over a span, as by their "Get mean..." counterparts.
	try
	{
		String category("pitch_tracking");
		auto method = Sound::get_pitch_tracker(Settings::get_string(category, "method"));
		double min_pitch = Settings::get_number(category, "minimum_pitch");
		double max_pitch = Settings::get_number(category, "maximum_pitch");
		double threshold = Settings::get_number(category, "voicing_threshold");
		double f0 = m.point ? m_sound->get_pitch(m.channel, method, t1, min_pitch, max_pitch, threshold)
		                    : m_sound->get_mean_pitch(m.channel, method, t1, t2, min_pitch, max_pitch, threshold);
		if (f0 > 0)
			m.pitch = f0;
	}
	catch (std::exception &) {}

	try
	{
		String category("formants");
		int nformant = (int) Settings::get_number(category, "number_of_formants");
		double nyquist = Settings::get_number(category, "max_frequency");
		double win_size = Settings::get_number(category, "window_size");
		int lpc_order = (int) Settings::get_number(category, "lpc_order");
		double time_step = Settings::get_number(category, "time_step");

		Array<double> formants;
		if (m.point)
		{
			formants = m_sound->get_formants(m.channel, t1, nformant, nyquist, win_size, lpc_order);
		}
		else
		{
			Array<double> times;
			for (double t = t1; t <= t2; t += time_step)
				times.append(t);
			if (times.empty())
				times.append((t1 + t2) / 2.0);
			formants = m_sound->get_formants(m.channel, times, nformant, nyquist, win_size, lpc_order);
		}
		for (int i = 0; i < nformant; i++)
		{
			double f = formants(i, 0);
			m.formants.push_back(f > 0 ? f : nan);
		}
	}
	catch (std::exception &) {}

	try
	{
		double min_pitch = Sound::default_intensity_min_pitch();
		m.intensity = m.point ? m_sound->get_intensity(m.channel, t1, min_pitch)
		                      : m_sound->get_mean_intensity(m.channel, t1, t2, min_pitch);
	}
	catch (std::exception &) {}

	return m;
}

void SoundView::applyAnalysisSettings()
{
	if (m_figure_dialog)
		m_figure_dialog->analysisSettingsChanged();

	for (auto *wf : m_waveforms)
		wf->readPitchSettings();
	for (auto *sg : m_spectrograms)
	{
		sg->readSettings();
		sg->readFormantSettings();
		sg->readPitchSettings();
		sg->update();
	}
	for (auto *pw : m_pitches)
	{
		pw->readSettings();
		pw->update();
	}
	for (auto *iw : m_intensities)
	{
		iw->readSettings();
		iw->update();
	}
}

void SoundView::updateToolbarDensity()
{
	if (!m_toolbar)
		return;

	QList<QToolButton *> labelled;
	for (auto *button : m_toolbar->findChildren<QToolButton *>())
	{
		if (button->property("segment").toBool() || button->property("labelled").toBool())
			labelled.append(button);
	}

	auto setStyle = [&labelled](Qt::ToolButtonStyle style) {
		for (auto *button : labelled)
		{
			if (button->toolButtonStyle() != style)
				button->setToolButtonStyle(style);
		}
	};

	// Try with labels first; drop them (icons and tooltips remain) if the toolbar would overflow.
	setStyle(Qt::ToolButtonTextBesideIcon);
	if (m_toolbar->sizeHint().width() > width())
		setStyle(Qt::ToolButtonIconOnly);
}

void SoundView::resizeEvent(QResizeEvent *event)
{
	View::resizeEvent(event);
	updateToolbarDensity();
}

void SoundView::showEvent(QShowEvent *event)
{
	View::showEvent(event);
	updateToolbarDensity();
}

void SoundView::createWaveforms(QVBoxLayout *layout)
{
	// No plots without a sound.
	if (!m_sound)
		return;

	// Stretch factor for large plots (waveforms, spectrograms).
	const int large_stretch = 2;

	// Channel 0 = average of all channels.
	auto *avg = new WaveformWidget(m_model, m_sound, 0, this);
	connect(avg, &WaveformWidget::yValueDescription, this, &SoundView::onYValueDescription);
	connect(avg, &WaveformWidget::anchorRequested, this, &SoundView::onAnchorRequested);
	m_waveforms.push_back(avg);
	layout->addWidget(avg, large_stretch);
	auto *avg_line = createSeparator();
	m_wave_lines.push_back(avg_line);
	layout->addWidget(avg_line);

	// One waveform per channel.
	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		auto *wf = new WaveformWidget(m_model, m_sound, c, this);
		connect(wf, &WaveformWidget::yValueDescription, this, &SoundView::onYValueDescription);
		connect(wf, &WaveformWidget::anchorRequested, this, &SoundView::onAnchorRequested);
		m_waveforms.push_back(wf);
		layout->addWidget(wf, large_stretch);
		auto *line = createSeparator();
		m_wave_lines.push_back(line);
		layout->addWidget(line);
	}
}

void SoundView::createSpectrograms(QVBoxLayout *layout)
{
	// No plots without a sound.
	if (!m_sound)
		return;

	const int large_stretch = 2;

	auto *avg = new SpectrogramWidget(m_model, m_sound, 0, this);
	avg->setVisible(false);
	connect(avg, &SpectrogramWidget::yValueDescription, this, &SoundView::onYValueDescription);
	connect(avg, &SpectrogramWidget::anchorRequested, this, &SoundView::onAnchorRequested);
	m_spectrograms.push_back(avg);
	layout->addWidget(avg, large_stretch);
	auto *avg_line = createSeparator();
	m_spectrogram_lines.push_back(avg_line);
	layout->addWidget(avg_line);

	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		auto *sg = new SpectrogramWidget(m_model, m_sound, c, this);
		sg->setVisible(false);
		connect(sg, &SpectrogramWidget::yValueDescription, this, &SoundView::onYValueDescription);
		connect(sg, &SpectrogramWidget::anchorRequested, this, &SoundView::onAnchorRequested);
		m_spectrograms.push_back(sg);
		layout->addWidget(sg, large_stretch);
		auto *line = createSeparator();
		m_spectrogram_lines.push_back(line);
		layout->addWidget(line);
	}
}

void SoundView::createPitchTracks(QVBoxLayout *layout)
{
	// No plots without a sound.
	if (!m_sound)
		return;

	const int small_stretch = 1;

	auto *avg = new PitchWidget(m_model, m_sound, 0, this);
	avg->setVisible(false);
	connect(avg, &PitchWidget::yValueDescription, this, &SoundView::onYValueDescription);
	connect(avg, &PitchWidget::anchorRequested, this, &SoundView::onAnchorRequested);
	m_pitches.push_back(avg);
	layout->addWidget(avg, small_stretch);
	auto *avg_line = createSeparator();
	m_pitch_lines.push_back(avg_line);
	layout->addWidget(avg_line);

	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		auto *pw = new PitchWidget(m_model, m_sound, c, this);
		pw->setVisible(false);
		connect(pw, &PitchWidget::yValueDescription, this, &SoundView::onYValueDescription);
		connect(pw, &PitchWidget::anchorRequested, this, &SoundView::onAnchorRequested);
		m_pitches.push_back(pw);
		layout->addWidget(pw, small_stretch);
		auto *line = createSeparator();
		m_pitch_lines.push_back(line);
		layout->addWidget(line);
	}
}

void SoundView::createIntensityTracks(QVBoxLayout *layout)
{
	// No plots without a sound.
	if (!m_sound)
		return;

	const int small_stretch = 1;

	auto *avg = new IntensityWidget(m_model, m_sound, 0, this);
	avg->setVisible(false);
	connect(avg, &IntensityWidget::yValueDescription, this, &SoundView::onYValueDescription);
	connect(avg, &IntensityWidget::anchorRequested, this, &SoundView::onAnchorRequested);
	m_intensities.push_back(avg);
	layout->addWidget(avg, small_stretch);
	auto *avg_line = createSeparator();
	m_intensity_lines.push_back(avg_line);
	layout->addWidget(avg_line);

	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		auto *iw = new IntensityWidget(m_model, m_sound, c, this);
		iw->setVisible(false);
		connect(iw, &IntensityWidget::yValueDescription, this, &SoundView::onYValueDescription);
		connect(iw, &IntensityWidget::anchorRequested, this, &SoundView::onAnchorRequested);
		m_intensities.push_back(iw);
		layout->addWidget(iw, small_stretch);
		auto *line = createSeparator();
		m_intensity_lines.push_back(line);
		layout->addWidget(line);
	}
}

QFrame *SoundView::createSeparator()
{
	// A 1 px strip between two plots, coloured by the theme's stylesheet (QFrame#laneSeparator).
	// The return type is kept as QFrame* to avoid churn in the m_*_lines vectors.
	auto *line = new QFrame(this);
	line->setFrameShape(QFrame::NoFrame);
	line->setObjectName(QStringLiteral("laneSeparator"));
	line->setFixedHeight(1);
	return line;
}


// ─────────────────────────────────────────────────
//  View interface
// ─────────────────────────────────────────────────

void SoundView::fillFigureSpec(SignalFigureSpec &spec) const
{
	// The plots the view shows, in its order: waveforms, spectrograms, pitch, intensity, each for the average of the
	// channels (if shown) and then the visible channels. Pitch is either a plot or a contour over the spectrograms.
	const bool pitch_overlay = pitchOverSpectrogram();
	std::vector<int> channels;
	if (m_show_average)
		channels.push_back(0);
	for (int c = 1; m_sound && c <= m_sound->nchannel(); c++)
	{
		if (std::find(m_visible_channels.begin(), m_visible_channels.end(), c) != m_visible_channels.end())
			channels.push_back(c);
	}
	if (channels.empty())
		channels.push_back(1);

	auto add = [&](FigurePanelKind kind, bool shown) {
		if (!shown) return;
		for (int c : channels)
		{
			FigurePanel panel;
			panel.kind = kind;
			panel.channel = c;
			// Spectrograms usually get more room than the other plots.
			panel.weight = (kind == FigurePanelKind::Spectrogram) ? 1.5 : 1;
			// The overlays the view shows.
			panel.formants = (kind == FigurePanelKind::Spectrogram) && m_show_formants;
			panel.pitch_overlay = (kind == FigurePanelKind::Spectrogram) && pitch_overlay;
			panel.pulses = (kind == FigurePanelKind::Waveform) && m_show_glottal_pulses;
			spec.panels.push_back(panel);
		}
	};
	add(FigurePanelKind::Waveform, m_show_waveform);
	add(FigurePanelKind::Spectrogram, m_show_spectrogram);
	add(FigurePanelKind::Pitch, m_show_pitch && !pitch_overlay);
	add(FigurePanelKind::Intensity, m_show_intensity);
}

Handle<Annotation> SoundView::figureAnnotation() const
{
	return Handle<Annotation>();
}

void SoundView::onAnonymize()
{
	TimeSpan selection;
	if (m_model->hasSpanSelection())
	{
		selection.start = m_model->selectionStart();
		selection.end = m_model->selectionEnd();
	}
	anonymizeFromView(this, m_sound, figureAnnotation(), selection, currentLayerIndex());
}

void SoundView::onExportFigure()
{
	if (!m_sound)
		return;

	if (m_figure_dialog)
	{
		m_figure_dialog->show();
		m_figure_dialog->raise();
		m_figure_dialog->activateWindow();
		return;
	}

	SignalFigureSpec spec;
	spec.t1 = m_model->windowStart();
	spec.t2 = m_model->windowEnd();
	fillFigureSpec(spec);

	auto p = path();
	QString base = QFileInfo(QString::fromUtf8(p.data(), (int) p.size())).completeBaseName();
	if (base.isEmpty())
		base = QStringLiteral("figure");

	m_figure_dialog = new SignalFigureDialog(spec, m_sound, figureAnnotation(), m_model, base, this);
	m_figure_dialog->show();
}

QString SoundView::label() const
{
	if (!m_sound)
		return {};
	auto lbl = m_sound->label();
	return tabLabel(QString::fromUtf8(lbl.data(), (int) lbl.size()));
}

String SoundView::path() const
{
	return m_sound ? m_sound->path() : String();
}


// ─────────────────────────────────────────────────
//  Status
// ─────────────────────────────────────────────────

void SoundView::updateStatusText()
{
	// The window and the selection are shown by the time readout and the Y axis. What remains (the value under the
	// mouse, the selected layer and event) goes to the main window's status bar while this view is shown.
	if (!isVisible())
		return;
	auto *main = qobject_cast<QMainWindow *>(window());
	if (!main)
		return;

	QStringList parts;
	if (!m_y_value_text.isEmpty())
		parts << m_y_value_text;
	if (!m_annot_status_text.isEmpty())
		parts << m_annot_status_text;

	if (parts.isEmpty())
		main->statusBar()->clearMessage();
	else
		main->statusBar()->showMessage(parts.join(QStringLiteral("  ·  ")));
}

void SoundView::onYValueDescription(const QString &text)
{
	m_y_value_text = text;
	updateStatusText();
}

void SoundView::setAnnotationStatus(const QString &text)
{
	m_annot_status_text = text;
	updateStatusText();
}

void SoundView::clearAnnotationStatus()
{
	m_annot_status_text.clear();
	updateStatusText();
}


// ─────────────────────────────────────────────────
//  Toolbar actions
// ─────────────────────────────────────────────────

void SoundView::onViewAll()
{
	m_model->viewAll();
}

void SoundView::onZoomIn()
{
	m_model->zoomIn();
}

void SoundView::onZoomOut()
{
	m_model->zoomOut();
}

void SoundView::onZoomToSelection()
{
	m_model->zoomToSelection();
}

void SoundView::onMoveForward()
{
	m_model->moveForward();
}

void SoundView::onMoveBackward()
{
	m_model->moveBackward();
}

void SoundView::onToggleMouseTracking(bool checked)
{
	Settings::set_value("enable_mouse_tracking", checked);
	// What the pointer was tracking goes with it.
	if (!checked)
		m_model->clearCursor();
	for (auto *wf : m_waveforms)
		wf->setMouseTracking(checked);
	for (auto *sg : m_spectrograms)
		sg->setMouseTracking(checked);
	for (auto *pw : m_pitches)
		pw->setMouseTracking(checked);
	for (auto *iw : m_intensities)
		iw->setMouseTracking(checked);
}

void SoundView::onToggleWaveform(bool checked)
{
	m_show_waveform = checked;
	Settings::set_value("sound_plots", "waveform", checked);
	updatePlotVisibility();
}

void SoundView::onToggleSpectrogram(bool checked)
{
	m_show_spectrogram = checked;
	Settings::set_value("sound_plots", "spectrogram", checked);
	updatePlotVisibility();
}

void SoundView::onViewSpectralSlice(SpectrumDisplayMode mode)
{
	if (!m_sound)
		return;

	using namespace speech;

	double t1, t2;

	if (m_model->hasSpanSelection())
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else if (m_model->hasPointSelection())
	{
		// Cursor at a single time point: ask the user for an analysis window duration.
		double cursor = m_model->selectionStart();

		// Default to 25 ms for spectral analysis (longer than the spectrogram window).
		double default_dur = 0.025;

		QDialog dlg(this);
		dlg.setWindowTitle(tr("FFT window duration"));
		dlg.setMinimumWidth(280);

		auto *layout = new QVBoxLayout(&dlg);
		layout->addWidget(new QLabel(
			tr("Window duration (seconds), centered at %1 s:").arg(cursor, 0, 'f', 4)));
		auto *edit = new QLineEdit(QString::number(default_dur, 'f', 4), &dlg);
		layout->addWidget(edit);
		layout->addStretch();
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		connect(edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);

		if (dlg.exec() != QDialog::Accepted)
			return;

		bool ok;
		double dur = edit->text().toDouble(&ok);
		if (!ok || dur <= 0)
		{
			QMessageBox::critical(this, tr("FFT spectrum"),
				tr("Invalid window duration."));
			return;
		}

		double half = dur / 2.0;
		t1 = cursor - half;
		t2 = cursor + half;

		// Clamp to the sound boundaries.
		if (t1 < 0) { t2 -= t1; t1 = 0; }
		if (t2 > m_sound->duration()) { t1 -= (t2 - m_sound->duration()); t2 = m_sound->duration(); }
		if (t1 < 0) t1 = 0;
	}
	else
	{
		QMessageBox::warning(this, tr("FFT spectrum"),
			tr("Please select a portion of the signal or place the cursor first."));
		return;
	}

	// Read analysis parameters from spectrogram settings.
	WindowType window_type = WindowType::Gaussian;
	double preemph = 50.0;
	double max_freq = 0.0;
	double dynamic_range = 70.0;

	try
	{
		String category("spectrogram");
		preemph = Settings::get_number(category, "preemphasis_threshold");
		dynamic_range = Settings::get_number(category, "dynamic_range");
		max_freq = Settings::get_number(category, "frequency_range");

		String win = Settings::get_string(category, "window_type");
		if (win == "Bartlett")        window_type = WindowType::Bartlett;
		else if (win == "Blackman")   window_type = WindowType::Blackman;
		else if (win == "Gaussian")   window_type = WindowType::Gaussian;
		else if (win == "Hamming")    window_type = WindowType::Hamming;
		else if (win == "Hann")       window_type = WindowType::Hann;
		else if (win == "Rectangular") window_type = WindowType::Rectangular;
	}
	catch (...) {}

	// Use the first visible channel (or 0 = average if showing the average).
	int channel = 0;
	if (!m_show_average && !m_visible_channels.empty())
		channel = m_visible_channels.front();

	// Determine LPC order if an LPC spectrum is requested.
	int lpc_order = 0;
	if (mode != SpectrumDisplayMode::FFT)
	{
		// Try to read the LPC order from the formant settings; otherwise use a
		// standard heuristic: 2 × (max_frequency / 1000) + 2.
		try {
			lpc_order = static_cast<int>(Settings::get_number("formants", "lpc_order"));
		}
		catch (...) {
			double effective_max = (max_freq > 0) ? max_freq : (m_sound->sample_rate() / 2.0);
			lpc_order = static_cast<int>(2.0 * effective_max / 1000.0) + 2;
		}
		if (lpc_order < 2) lpc_order = 2;
	}

	try
	{
		auto spec = Handle<Spectrum>::make(nullptr, m_sound, channel, t1, t2,
			window_type, 2, preemph, max_freq, dynamic_range, lpc_order);
		auto *view = new SpectrumView(spec, mode, this);
		view->setAttribute(Qt::WA_DeleteOnClose);
		view->show();
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Spectral slice"),
			QString::fromUtf8(e.what()));
	}
}

void SoundView::onToggleIntensity(bool checked)
{
	m_show_intensity = checked;
	Settings::set_value("sound_plots", "intensity", checked);
	updatePlotVisibility();
}

void SoundView::onToggleFormants(bool checked)
{
	m_show_formants = checked;
	Settings::set_value("sound_plots", "formants", checked);
	for (auto *sg : m_spectrograms)
		sg->setShowFormants(checked);
}

void SoundView::onToggleGlottalPulses(bool checked)
{
	m_show_glottal_pulses = checked;
	Settings::set_value("sound_plots", "glottal_pulses", checked);
	// Pulses are overlaid on each waveform widget, not on the average track.
	// The average channel still receives the toggle so the user can opt in
	// from the average view too (it computes on the per-frame mean).
	for (auto *wf : m_waveforms)
		wf->setShowGlottalPulses(checked);
}

// ─────────────────────────────────────────────────
//  Voice quality report
// ─────────────────────────────────────────────────

namespace {

// Format a relative jitter / shimmer measure as a percentage with three
// fractional digits, or "(undefined)" if NaN.
QString fmtPercent(double x)
{
	if (std::isnan(x)) return QObject::tr("(undefined)");
	return QString::number(100.0 * x, 'f', 3) + QStringLiteral(" %");
}

QString fmtMicroseconds(double seconds)
{
	if (std::isnan(seconds)) return QObject::tr("(undefined)");
	return QString::number(seconds * 1e6, 'f', 2) + QStringLiteral(" µs");
}

QString fmtDb(double db)
{
	if (std::isnan(db)) return QObject::tr("(undefined)");
	return QString::number(db, 'f', 3) + QStringLiteral(" dB");
}

} // namespace

void SoundView::onVoiceReport()
{
	if (!m_sound)
		return;

	if (!m_model->hasSpanSelection())
	{
		QMessageBox::warning(this, tr("Cannot compute voice report"),
			tr("Please select a time interval first.\n\nA single-point selection is not enough — "
			   "the voice report needs a span of voiced speech to estimate jitter, shimmer and HNR."));
		return;
	}

	double t1 = m_model->selectionStart();
	double t2 = m_model->selectionEnd();

	QString heading = tr("Voice report (%1 s – %2 s, duration %3 s)")
		.arg(t1, 0, 'f', 4).arg(t2, 0, 'f', 4).arg(t2 - t1, 0, 'f', 4);

	// The pitch tracker's options from the pitch settings, so that the report agrees with the pitch contour on display.
	// The report states the range and whatever differs from Praat's defaults, so that it can be reproduced.
	const auto opts = Sound::default_voice_pitch_options();
	QString body = tr("Pitch range: %1–%2 Hz\n").arg(opts.f0_min).arg(opts.f0_max);
	{
		const speech::VoicePitchOptions praat;
		QStringList changed;
		if (opts.voicing_threshold != praat.voicing_threshold)
			changed << tr("voicing threshold %1").arg(opts.voicing_threshold);
		if (opts.silence_threshold != praat.silence_threshold)
			changed << tr("silence threshold %1").arg(opts.silence_threshold);
		if (opts.octave_cost != praat.octave_cost)
			changed << tr("octave cost %1").arg(opts.octave_cost);
		if (opts.octave_jump_cost != praat.octave_jump_cost)
			changed << tr("octave-jump cost %1").arg(opts.octave_jump_cost);
		if (opts.voicing_cost != praat.voicing_cost)
			changed << tr("voiced/unvoiced cost %1").arg(opts.voicing_cost);
		if (opts.use_gaussian)
			changed << tr("Gaussian window");
		if (!changed.isEmpty())
			body += tr("Pitch tracker: %1\n").arg(changed.join(QStringLiteral(", ")));
		try
		{
			if (PitchParams::from_settings().algorithm != speech::PitchTracker::Praat)
				body += tr("Pitch tracker: Praat's, with its default thresholds and costs (not that of the pitch settings)\n");
		}
		catch (...) { }
	}
	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		const bool mono = m_sound->is_mono();
		const QString ind = mono ? QString() : QStringLiteral("  ");

		for (int ch : visibleChannels())
		{
			// Single-shot computation: the kernel owns pulse detection,
			// jitter/shimmer aggregation, period summary and HNR. The GUI
			// only formats.
			auto r = m_sound->compute_voice_report(ch, t1, t2, opts);

			if (!mono)
				body += QStringLiteral("%1:\n").arg(channelLabel(ch));

			body += ind + tr("Pulses\n");
			body += ind + tr("  Number of pulses: %1\n").arg(r.num_pulses);
			if (!std::isnan(r.mean_period))
			{
				body += ind + tr("  Mean period: %1 ms\n")
					.arg(r.mean_period * 1000.0, 0, 'f', 3);
			}
			else
			{
				body += ind + tr("  Mean period: (undefined — too few in-range periods)\n");
			}

			body += ind + tr("Voicing\n");
			if (!std::isnan(r.voiced_frame_fraction))
			{
				body += ind + tr("  Fraction of voiced frames: %1 %\n")
					.arg(100.0 * r.voiced_frame_fraction, 0, 'f', 1);
			}
			else
			{
				body += ind + tr("  Fraction of voiced frames: (undefined — pitch tracker produced no frames)\n");
			}

			body += ind + tr("Pitch\n");
			if (!std::isnan(r.mean_f0))
			{
				body += ind + tr("  Mean F0: %1 Hz\n")
					.arg(r.mean_f0, 0, 'f', 1);
			}
			else
			{
				body += ind + tr("  Mean F0: (undefined — no voiced frames)\n");
			}

			body += ind + tr("Jitter\n");
			body += ind + tr("  Local:                %1\n").arg(fmtPercent(r.jitter_local));
			body += ind + tr("  Local, absolute:      %1\n").arg(fmtMicroseconds(r.jitter_local_abs));
			body += ind + tr("  RAP:                  %1\n").arg(fmtPercent(r.jitter_rap));
			body += ind + tr("  PPQ5:                 %1\n").arg(fmtPercent(r.jitter_ppq5));
			body += ind + tr("  DDP:                  %1\n").arg(fmtPercent(r.jitter_ddp));

			body += ind + tr("Shimmer\n");
			body += ind + tr("  Local:                %1\n").arg(fmtPercent(r.shimmer_local));
			body += ind + tr("  Local, in dB:         %1\n").arg(fmtDb(r.shimmer_local_db));
			body += ind + tr("  APQ3:                 %1\n").arg(fmtPercent(r.shimmer_apq3));
			body += ind + tr("  APQ5:                 %1\n").arg(fmtPercent(r.shimmer_apq5));
			body += ind + tr("  APQ11:                %1\n").arg(fmtPercent(r.shimmer_apq11));

			body += ind + tr("Harmonics-to-noise ratio (mean over voiced frames):\n");
			body += ind + tr("  HNR:                  %1\n").arg(fmtDb(r.hnr));
			body += QStringLiteral("\n");
		}

		QApplication::restoreOverrideCursor();
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(this, tr("Measurement error"), QString::fromUtf8(e.what()));
		return;
	}

	// Inlined writeToOutput: that helper is defined later in the file, so
	// calling it from here would be a forward-reference error. The body
	// is the same: trim trailing newlines and forward to the output panel.
	while (body.endsWith('\n'))
		body.chop(1);
	if (auto *output = OutputPanel::instance())
		output->appendResult(heading, body);
}

void SoundView::onTogglePitch(bool checked)
{
	m_show_pitch = checked;
	Settings::set_value("sound_plots", "pitch", checked);
	updatePlotVisibility();
}

void SoundView::onPitchPlacementChanged(QAction *action)
{
	m_pitch_overlay = (action == m_pitch_overlay_action);
	Settings::set_value("sound_plots", "pitch_overlay", m_pitch_overlay);
	updatePlotVisibility();
}

void SoundView::onGoToTime()
{
	QDialog dlg(this);
	dlg.setWindowTitle(tr("Go to time..."));
	dlg.setMinimumWidth(280);

	auto *layout = new QVBoxLayout(&dlg);
	layout->addWidget(new QLabel(tr("Time (seconds):")));
	auto *edit = new QLineEdit(&dlg);
	layout->addWidget(edit);
	layout->addStretch();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	connect(edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);

	if (dlg.exec() != QDialog::Accepted)
		return;

	bool ok;
	double t = edit->text().toDouble(&ok);
	if (!ok)
	{
		QMessageBox::critical(this, tr("Go to time"),
			tr("Invalid time value."));
		return;
	}

	// Clamp to the sound's time range.
	double dur = m_model->duration();
	if (t < 0) t = 0;
	if (t > dur) t = dur;

	// Place the cursor (point selection) at the requested time.
	m_model->setSelection(t, t);

	// If the point is already inside the current window, we're done.
	if (t >= m_model->windowStart() && t <= m_model->windowEnd())
		return;

	// Otherwise, centre the window on the requested time, keeping the same duration.
	double win_dur = m_model->windowDuration();
	double new_start = t - win_dur / 2.0;
	double new_end = t + win_dur / 2.0;

	// Shift the window so it stays within the sound boundaries.
	if (new_start < 0) {
		new_end -= new_start; // shift right
		new_start = 0;
	}
	if (new_end > dur) {
		new_start -= (new_end - dur); // shift left
		new_end = dur;
	}
	if (new_start < 0) new_start = 0;

	m_model->setViewport(new_start, new_end);
}

void SoundView::onMoveToZeroCrossing()
{
	if (!m_sound)
		return;

	if (!m_model->hasSelection())
		return;

	// Search the channel the user is looking at: the average if it is shown, else the first visible channel.
	int channel = 0;
	if (!m_show_average && !m_visible_channels.empty())
		channel = m_visible_channels.front();

	double t1 = m_model->selectionStart();
	double t2 = m_model->selectionEnd();
	double z1 = m_sound->nearest_zero_crossing(channel, t1);
	if (std::isnan(z1))
	{
		QMessageBox::information(this, tr("Zero crossing"),
			tr("There is no zero crossing in this sound (the signal never changes sign)."));
		return;
	}

	if (m_model->hasPointSelection())
	{
		m_model->setSelection(z1, z1);
	}
	else
	{
		// Snapping is monotonic, so z2 >= z1. If both edges reach the same crossing, the selection becomes a cursor.
		double z2 = m_sound->nearest_zero_crossing(channel, t2);
		m_model->setSelection(z1, z2);
	}
}

void SoundView::onSelectWindow()
{
	QDialog dlg(this);
	dlg.setWindowTitle(tr("Set selection window..."));
	dlg.setMinimumWidth(300);

	auto *layout = new QVBoxLayout(&dlg);

	layout->addWidget(new QLabel(tr("From (seconds):")));
	auto *from_edit = new QLineEdit(&dlg);
	layout->addWidget(from_edit);

	layout->addWidget(new QLabel(tr("To (seconds):")));
	auto *to_edit = new QLineEdit(&dlg);
	layout->addWidget(to_edit);

	layout->addStretch();

	auto *button_box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	layout->addWidget(button_box);

	connect(button_box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(button_box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	// Allow pressing Enter to accept.
	connect(from_edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);
	connect(to_edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);

	if (dlg.exec() == QDialog::Accepted)
	{
		bool ok1, ok2;
		double from = from_edit->text().toDouble(&ok1);
		double to = to_edit->text().toDouble(&ok2);

		if (!ok1 || !ok2)
		{
			QMessageBox::critical(this, tr("Selection error"),
				tr("Could not parse the time values."));
			return;
		}

		if (from < 0) from = 0;
		if (to > m_model->duration()) to = m_model->duration();

		if (from >= to)
		{
			QMessageBox::critical(this, tr("Selection error"),
				tr("The start time must be less than the end time."));
			return;
		}

		m_model->setViewport(from, to);
	}
}


// ─────────────────────────────────────────────────
//  Measurements: helpers
// ─────────────────────────────────────────────────

static void writeToOutput(const QString &heading, QString body)
{
	while (body.endsWith('\n'))
		body.chop(1);
	auto *output = OutputPanel::instance();
	if (output)
		output->appendResult(heading, body);
}

static void writeError(QWidget *parent, const QString &msg)
{
	QMessageBox::critical(parent, QObject::tr("Measurement error"), msg);
}

// Read the global Hz decimal-places setting (0 = round to nearest Hz).
static int hzDecimals()
{
	try { return Settings::get_int("display", "hz_decimals"); }
	catch (...) { return 0; }
}


// ─────────────────────────────────────────────────
//  Measurements: Formants
// ─────────────────────────────────────────────────

void SoundView::onGetFormants()
{
	if (!m_sound)
		return;

	if (!m_model->hasSelection())
	{
		QMessageBox::warning(this, tr("Cannot measure formants"),
			tr("First select a point or a portion of the signal."));
		return;
	}

	double t;
	if (m_model->hasSpanSelection())
		t = (m_model->selectionStart() + m_model->selectionEnd()) / 2.0;
	else
		t = m_model->selectionStart();

	try
	{
		String category("formants");
		int nformant = (int) Settings::get_number(category, "number_of_formants");
		double nyquist = Settings::get_number(category, "max_frequency");
		double win_size = Settings::get_number(category, "window_size");
		int lpc_order = (int) Settings::get_number(category, "lpc_order");

		QString heading = tr("Formants at %1 s").arg(t, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			auto formants = m_sound->get_formants(ch, t, nformant, nyquist, win_size, lpc_order);

			if (!m_sound->is_mono())
				body += QStringLiteral("  %1:\n").arg(channelLabel(ch));

			for (int i = 0; i < nformant; i++)
			{
				double freq = formants(i, 0);
				double bw = formants(i, 1);
				QString indent = m_sound->is_mono() ? "" :  "  ";
				if (freq > 0)
					body += tr("%1F%2 = %3 Hz  (bandwidth = %4 Hz)\n").arg(indent).arg(i + 1).arg(freq, 0, 'f', hzDecimals()).arg(bw, 0, 'f', hzDecimals());
				else
					body += tr("%1F%2 = undefined\n").arg(indent).arg(i + 1);
			}
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}

void SoundView::onGetMeanFormants()
{
	if (!m_sound)
		return;

	double t1, t2;
	if (m_model->hasSpanSelection())
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else
	{
		t1 = m_model->windowStart();
		t2 = m_model->windowEnd();
	}

	try
	{
		String category("formants");
		int nformant = (int) Settings::get_number(category, "number_of_formants");
		double nyquist = Settings::get_number(category, "max_frequency");
		double win_size = Settings::get_number(category, "window_size");
		int lpc_order = (int) Settings::get_number(category, "lpc_order");
		double time_step = Settings::get_number(category, "time_step");

		// Build a set of time points across the interval.
		Array<double> times;
		for (double t = t1; t <= t2; t += time_step)
			times.append(t);
		if (times.empty())
			times.append((t1 + t2) / 2.0);

		QString heading = tr("Mean formants (%1–%2 s)").arg(t1, 0, 'f', 4).arg(t2, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			auto formants = m_sound->get_formants(ch, times, nformant, nyquist, win_size, lpc_order);

			if (!m_sound->is_mono())
				body += QStringLiteral("  %1:\n").arg(channelLabel(ch));

			for (int i = 0; i < nformant; i++)
			{
				double freq = formants(i, 0);
				double bw = formants(i, 1);
				QString indent = m_sound->is_mono() ? "  " : "    ";
				if (freq > 0)
					body += tr("%1F%2 = %3 Hz  (bandwidth = %4 Hz)\n").arg(indent).arg(i + 1).arg(freq, 0, 'f', hzDecimals()).arg(bw, 0, 'f', hzDecimals());
				else
					body += tr("%1F%2 = undefined\n").arg(indent).arg(i + 1);
			}
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}


// ─────────────────────────────────────────────────
//  Measurements: Pitch
// ─────────────────────────────────────────────────

void SoundView::onGetPitch()
{
	if (!m_sound)
		return;

	if (!m_model->hasSelection())
	{
		QMessageBox::warning(this, tr("Cannot measure pitch"),
			tr("First select a point or a portion of the signal."));
		return;
	}

	double t;
	if (m_model->hasSpanSelection())
		t = (m_model->selectionStart() + m_model->selectionEnd()) / 2.0;
	else
		t = m_model->selectionStart();

	try
	{
		String category("pitch_tracking");
		auto method_str = Settings::get_string(category, "method");
		auto method = Sound::get_pitch_tracker(method_str);
		double min_pitch = Settings::get_number(category, "minimum_pitch");
		double max_pitch = Settings::get_number(category, "maximum_pitch");
		double threshold = Settings::get_number(category, "voicing_threshold");

		QString heading = tr("Pitch at %1 s").arg(t, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			double f0 = m_sound->get_pitch(ch, method, t, min_pitch, max_pitch, threshold);
			QString value = (f0 > 0) ? tr("%1 Hz").arg(f0, 0, 'f', hzDecimals()) : tr("undefined");

			if (m_sound->is_mono())
				body += tr("%1").arg(value);
			else
				body += QStringLiteral("  %1: %2\n").arg(channelLabel(ch), value);
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}

void SoundView::onGetMeanPitch()
{
	if (!m_sound)
		return;

	double t1, t2;
	if (m_model->hasSpanSelection())
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else
	{
		t1 = m_model->windowStart();
		t2 = m_model->windowEnd();
	}

	try
	{
		String category("pitch_tracking");
		auto method_str = Settings::get_string(category, "method");
		auto method = Sound::get_pitch_tracker(method_str);
		double min_pitch = Settings::get_number(category, "minimum_pitch");
		double max_pitch = Settings::get_number(category, "maximum_pitch");
		double threshold = Settings::get_number(category, "voicing_threshold");

		QString heading = tr("Mean pitch (%1–%2 s)").arg(t1, 0, 'f', 4).arg(t2, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			double f0 = m_sound->get_mean_pitch(ch, method, t1, t2, min_pitch, max_pitch, threshold);
			QString value = (f0 > 0) ? tr("%1 Hz").arg(f0, 0, 'f', hzDecimals()) : tr("undefined");

			if (m_sound->is_mono())
				body += tr("%1").arg(value);
			else
				body += QStringLiteral("  %1: %2\n").arg(channelLabel(ch), value);
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}


// ─────────────────────────────────────────────────
//  Measurements: Intensity
// ─────────────────────────────────────────────────

void SoundView::onGetIntensity()
{
	if (!m_sound)
		return;

	if (!m_model->hasSelection())
	{
		QMessageBox::warning(this, tr("Cannot measure intensity"),
			tr("First select a point or a portion of the signal."));
		return;
	}

	double t;
	if (m_model->hasSpanSelection())
		t = (m_model->selectionStart() + m_model->selectionEnd()) / 2.0;
	else
		t = m_model->selectionStart();

	try
	{
		QString heading = tr("Intensity at %1 s").arg(t, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			double dB = m_sound->get_intensity(ch, t, Sound::default_intensity_min_pitch());
			QString value = tr("%1 dB").arg(dB, 0, 'f', 1);

			if (m_sound->is_mono())
				body += tr("%1").arg(value);
			else
				body += QStringLiteral("  %1: %2\n").arg(channelLabel(ch), value);
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}

void SoundView::onGetMeanIntensity()
{
	if (!m_sound)
		return;

	double t1, t2;
	if (m_model->hasSpanSelection())
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else
	{
		t1 = m_model->windowStart();
		t2 = m_model->windowEnd();
	}

	try
	{
		QString heading = tr("Mean intensity (%1–%2 s)").arg(t1, 0, 'f', 4).arg(t2, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			double dB = m_sound->get_mean_intensity(ch, t1, t2, Sound::default_intensity_min_pitch());
			QString value = tr("%1 dB").arg(dB, 0, 'f', 1);

			if (m_sound->is_mono())
				body += tr("%1").arg(value);
			else
				body += QStringLiteral("  %1: %2\n").arg(channelLabel(ch), value);
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}

// ─────────────────────────────────────────────────
//  Measurements: spectral level
// ─────────────────────────────────────────────────

void SoundView::onGetSpectralLevel()
{
	if (!m_sound)
		return;

	if (!m_model->hasSelection())
	{
		QMessageBox::warning(this, tr("Cannot measure spectral level"),
			tr("First select a point or a portion of the signal."));
		return;
	}

	// The last values entered, for the next measurement.
	static double last_frequency = 1000.0;
	static double last_duration = 0.025;

	const bool span = m_model->hasSpanSelection();
	const double cursor = m_model->selectionStart();

	QDialog dlg(this);
	dlg.setWindowTitle(tr("Spectral level"));
	dlg.setMinimumWidth(300);
	auto *layout = new QVBoxLayout(&dlg);
	layout->addWidget(new QLabel(tr("Frequency (Hz):")));
	auto *freq_edit = new QLineEdit(QString::number(last_frequency), &dlg);
	layout->addWidget(freq_edit);
	QLineEdit *dur_edit = nullptr;
	if (!span)
	{
		layout->addWidget(new QLabel(tr("Window duration (seconds), centered at %1 s:").arg(cursor, 0, 'f', 4)));
		dur_edit = new QLineEdit(QString::number(last_duration, 'f', 4), &dlg);
		layout->addWidget(dur_edit);
	}
	layout->addStretch();
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	connect(freq_edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);
	if (dur_edit)
		connect(dur_edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);

	if (dlg.exec() != QDialog::Accepted)
		return;

	bool ok;
	double frequency = freq_edit->text().toDouble(&ok);
	if (!ok || frequency < 0 || frequency > m_sound->sample_rate() / 2.0)
	{
		QMessageBox::critical(this, tr("Spectral level"),
			tr("Invalid frequency: it must lie between 0 and %1 Hz.").arg(m_sound->sample_rate() / 2.0));
		return;
	}
	last_frequency = frequency;

	double t1, t2;
	if (span)
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else
	{
		double dur = dur_edit->text().toDouble(&ok);
		if (!ok || dur <= 0)
		{
			QMessageBox::critical(this, tr("Spectral level"), tr("Invalid window duration."));
			return;
		}
		last_duration = dur;
		t1 = cursor - dur / 2;
		t2 = cursor + dur / 2;
	}

	// The analysis of the FFT spectrum view: window type and pre-emphasis from the spectrogram settings.
	speech::WindowType window_type;
	double preemphasis;
	Sound::default_spectral_level_settings(window_type, preemphasis);

	try
	{
		QString heading = span
			? tr("Spectral level at %1 Hz (%2–%3 s)").arg(frequency, 0, 'f', hzDecimals())
				.arg(t1, 0, 'f', 4).arg(t2, 0, 'f', 4)
			: tr("Spectral level at %1 Hz (%2 s, window %3 s)").arg(frequency, 0, 'f', hzDecimals())
				.arg(cursor, 0, 'f', 4).arg(t2 - t1, 0, 'f', 4);
		QString body;

		for (int ch : visibleChannels())
		{
			double dB = m_sound->get_spectral_level(ch, t1, t2, frequency, window_type, preemphasis);
			QString value = tr("%1 dB").arg(dB, 0, 'f', 1);

			if (m_sound->is_mono())
				body += value;
			else
				body += QStringLiteral("  %1: %2\n").arg(channelLabel(ch), value);
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}


// ─────────────────────────────────────────────────
//  Measurements: H1–H2
// ─────────────────────────────────────────────────

// The lines of an H1–H2 report, each preceded by `indent`. `mean` adds the number of voiced frames.
static QString formatHarmonics(const speech::HarmonicAmplitudes &h, const QString &indent, bool mean)
{
	auto dB = [](double x) {
		return std::isfinite(x) ? QObject::tr("%1 dB").arg(x, 0, 'f', 2) : QObject::tr("undefined");
	};
	auto hz = [](double x) {
		return std::isfinite(x) ? QObject::tr("%1 Hz").arg(x, 0, 'f', hzDecimals()) : QObject::tr("undefined");
	};

	if (!std::isfinite(h.h1h2))
		return indent + (mean ? QObject::tr("H1–H2 = undefined (no voiced frame)\n")
		                      : QObject::tr("H1–H2 = undefined (unvoiced)\n"));

	QString body;
	body += indent + QObject::tr("H1–H2   = %1\n").arg(dB(h.h1h2));
	if (std::isfinite(h.h1h2_corrected))
		body += indent + QObject::tr("H1*–H2* = %1\n").arg(dB(h.h1h2_corrected));
	else
		body += indent + QObject::tr("H1*–H2* = undefined (formants not measured)\n");
	body += indent + QObject::tr("  F0 = %1").arg(hz(h.f0));
	if (mean)
		body += QObject::tr(" (%n voiced frame(s))", nullptr, int(h.voiced_frames));
	body += QStringLiteral("\n");
	body += indent + QObject::tr("  H1 = %1 (at %2), H2 = %3 (at %4)\n")
		.arg(dB(h.h1), hz(h.h1_frequency), dB(h.h2), hz(h.h2_frequency));
	if (std::isfinite(h.h1h2_corrected))
	{
		body += indent + QObject::tr("  H1* = %1, H2* = %2\n").arg(dB(h.h1_corrected), dB(h.h2_corrected));
		body += indent + QObject::tr("  F1 = %1 (bandwidth %2), F2 = %3 (bandwidth %4)\n")
			.arg(hz(h.f1), hz(h.b1), hz(h.f2), hz(h.b2));
	}

	return body;
}

void SoundView::onGetH1H2()
{
	if (!m_sound)
		return;

	if (!m_model->hasSelection())
	{
		QMessageBox::warning(this, tr("Cannot measure H1–H2"),
			tr("First select a point or a portion of the signal."));
		return;
	}

	double t;
	if (m_model->hasSpanSelection())
		t = (m_model->selectionStart() + m_model->selectionEnd()) / 2.0;
	else
		t = m_model->selectionStart();

	try
	{
		auto settings = Sound::default_harmonic_settings();
		QString heading = tr("H1–H2 at %1 s").arg(t, 0, 'f', 4);
		QString body;
		const bool mono = m_sound->is_mono();

		for (int ch : visibleChannels())
		{
			auto h = m_sound->get_harmonics(ch, t, settings);
			if (!mono)
				body += QStringLiteral("%1:\n").arg(channelLabel(ch));
			body += formatHarmonics(h, mono ? QString() : QStringLiteral("  "), false);
		}

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}

void SoundView::onGetMeanH1H2()
{
	if (!m_sound)
		return;

	double t1, t2;
	if (m_model->hasSpanSelection())
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else
	{
		t1 = m_model->windowStart();
		t2 = m_model->windowEnd();
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		auto settings = Sound::default_harmonic_settings();
		QString heading = tr("Mean H1–H2 (%1–%2 s)").arg(t1, 0, 'f', 4).arg(t2, 0, 'f', 4);
		QString body;
		const bool mono = m_sound->is_mono();

		for (int ch : visibleChannels())
		{
			auto h = m_sound->get_mean_harmonics(ch, t1, t2, settings);
			if (!mono)
				body += QStringLiteral("%1:\n").arg(channelLabel(ch));
			body += formatHarmonics(h, mono ? QString() : QStringLiteral("  "), true);
		}

		QApplication::restoreOverrideCursor();
		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		writeError(this, QString::fromUtf8(e.what()));
	}
}

void SoundView::onViewSpectralMoments()
{
	if (!m_sound)
		return;

	using namespace speech;

	if (!m_model->hasSelection())
	{
		QMessageBox::warning(this, tr("Spectral shape"),
			tr("Please select a portion of the signal or place the cursor first."));
		return;
	}

	double t1, t2;

	if (m_model->hasSpanSelection())
	{
		t1 = m_model->selectionStart();
		t2 = m_model->selectionEnd();
	}
	else
	{
		double cursor = m_model->selectionStart();

		double default_dur = 0.025;

		QDialog dlg(this);
		dlg.setWindowTitle(tr("Spectral shape — window duration"));
		dlg.setMinimumWidth(280);

		auto *layout = new QVBoxLayout(&dlg);
		layout->addWidget(new QLabel(
			tr("Window duration (seconds), centered at %1 s:").arg(cursor, 0, 'f', 4)));
		auto *edit = new QLineEdit(QString::number(default_dur, 'f', 4), &dlg);
		layout->addWidget(edit);
		layout->addStretch();
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		connect(edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);

		if (dlg.exec() != QDialog::Accepted)
			return;

		bool ok;
		double dur = edit->text().toDouble(&ok);
		if (!ok || dur <= 0)
		{
			QMessageBox::critical(this, tr("Spectral shape"),
				tr("Invalid window duration."));
			return;
		}

		double half = dur / 2.0;
		t1 = cursor - half;
		t2 = cursor + half;

		if (t1 < 0) { t2 -= t1; t1 = 0; }
		if (t2 > m_sound->duration()) { t1 -= (t2 - m_sound->duration()); t2 = m_sound->duration(); }
		if (t1 < 0) t1 = 0;
	}

	// Read pre-emphasis from spectrogram settings.
	double preemph = 50.0;
	WindowType window_type = WindowType::Hamming;
	double max_freq = 0.0;

	try
	{
		String category("spectrogram");
		preemph = Settings::get_number(category, "preemphasis_threshold");
		max_freq = Settings::get_number(category, "frequency_range");

		String win = Settings::get_string(category, "window_type");
		if (win == "Bartlett")        window_type = WindowType::Bartlett;
		else if (win == "Blackman")   window_type = WindowType::Blackman;
		else if (win == "Gaussian")   window_type = WindowType::Gaussian;
		else if (win == "Hamming")    window_type = WindowType::Hamming;
		else if (win == "Hann")       window_type = WindowType::Hann;
		else if (win == "Rectangular") window_type = WindowType::Rectangular;
	}
	catch (...) {}

	int channel = 0;
	if (!m_show_average && !m_visible_channels.empty())
		channel = m_visible_channels.front();

	try
	{
		double duration = t2 - t1;
		double center = (t1 + t2) / 2.0;
		auto sm = compute_spectral_shape_at(m_sound, channel, center,
			duration, window_type, 0.0, max_freq, preemph);

		QString heading = tr("Spectral shape at %1 s (window %2 s)")
			.arg(center, 0, 'f', 4).arg(duration, 0, 'f', 4);
		QString body;

		if (std::isfinite(sm.cog))
			body += tr("  COG:      %1 Hz\n").arg(sm.cog, 0, 'f', 1);
		if (std::isfinite(sm.spread))
			body += tr("  Spread:   %1 Hz\n").arg(sm.spread, 0, 'f', 1);
		if (std::isfinite(sm.skewness))
			body += tr("  Skewness: %1\n").arg(sm.skewness, 0, 'f', 4);
		if (std::isfinite(sm.kurtosis))
			body += tr("  Kurtosis: %1\n").arg(sm.kurtosis, 0, 'f', 4);
		if (std::isfinite(sm.flatness))
			body += tr("  Flatness: %1 dB (ratio %2)\n").arg(sm.flatness, 0, 'f', 2)
				.arg(flatness_to_ratio(sm.flatness), 0, 'g', 4);

		writeToOutput(heading, body);
	}
	catch (std::exception &e)
	{
		writeError(this, QString::fromUtf8(e.what()));
	}
}

void SoundView::updatePlotVisibility()
{
	// No plots without a sound.
	if (!m_sound)
	{
		m_y_axis->update();
		return;
	}

	// Helper: set widget and its trailing separator line to the same visibility.
	auto setVisible = [](QWidget *widget, QFrame *line, bool visible)
	{
		widget->setVisible(visible);
		line->setVisible(visible);
	};

	// Waveforms + lines: honour both m_show_waveform and channel visibility.
	setVisible(m_waveforms[0], m_wave_lines[0], m_show_waveform && m_show_average);
	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		bool ch_visible = std::find(m_visible_channels.begin(),
			m_visible_channels.end(), c) != m_visible_channels.end();
		setVisible(m_waveforms[c], m_wave_lines[c], m_show_waveform && ch_visible);
	}

	// Spectrograms + lines.
	setVisible(m_spectrograms[0], m_spectrogram_lines[0], m_show_spectrogram && m_show_average);
	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		bool ch_visible = std::find(m_visible_channels.begin(),
			m_visible_channels.end(), c) != m_visible_channels.end();
		setVisible(m_spectrograms[c], m_spectrogram_lines[c], m_show_spectrogram && ch_visible);
	}

	// Pitch tracks + lines. The pitch is shown in one place: in these tracks, or over the spectrograms (below).
	const bool pitch_overlay = pitchOverSpectrogram();
	const bool pitch_tracks = m_show_pitch && !pitch_overlay;
	setVisible(m_pitches[0], m_pitch_lines[0], pitch_tracks && m_show_average);
	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		bool ch_visible = std::find(m_visible_channels.begin(),
			m_visible_channels.end(), c) != m_visible_channels.end();
		setVisible(m_pitches[c], m_pitch_lines[c], pitch_tracks && ch_visible);
	}

	// Intensity tracks + lines.
	setVisible(m_intensities[0], m_intensity_lines[0], m_show_intensity && m_show_average);
	for (int c = 1; c <= m_sound->nchannel(); c++)
	{
		bool ch_visible = std::find(m_visible_channels.begin(),
			m_visible_channels.end(), c) != m_visible_channels.end();
		setVisible(m_intensities[c], m_intensity_lines[c], m_show_intensity && ch_visible);
	}

	// Formants are overlaid on spectrograms, not separate widgets. So is the pitch, when it is placed there.
	for (auto *sg : m_spectrograms)
	{
		sg->setShowFormants(m_show_formants);
		sg->setShowPitch(pitch_overlay);
	}

	// Glottal pulses are overlaid on waveforms, not separate widgets.
	for (auto *wf : m_waveforms)
		wf->setShowGlottalPulses(m_show_glottal_pulses);

	m_y_axis->update();
	updateTopPlot();
}

void SoundView::updateTopPlot()
{
	// Clear the top flag on all plots.
	for (auto *wf : m_waveforms) wf->setTopPlot(false);
	for (auto *sg : m_spectrograms) sg->setTopPlot(false);
	for (auto *pw : m_pitches) pw->setTopPlot(false);
	for (auto *iw : m_intensities) iw->setTopPlot(false);

	// The top plot is the first non-hidden widget in layout order:
	// waveforms → spectrograms → pitches → intensities.
	// We use !isHidden() rather than isVisible() because the latter
	// returns false during construction when the parent window has
	// not been shown yet.
	for (auto *wf : m_waveforms) {
		if (!wf->isHidden()) { wf->setTopPlot(true); return; }
	}
	for (auto *sg : m_spectrograms) {
		if (!sg->isHidden()) { sg->setTopPlot(true); return; }
	}
	for (auto *pw : m_pitches) {
		if (!pw->isHidden()) { pw->setTopPlot(true); return; }
	}
	for (auto *iw : m_intensities) {
		if (!iw->isHidden()) { iw->setTopPlot(true); return; }
	}
}

void SoundView::onScalingChanged(QAction *action)
{
	auto mode = static_cast<Scaling>(action->data().toInt());
	for (auto *wf : m_waveforms)
		wf->setScaling(mode);
	m_y_axis->update();
}


// ─────────────────────────────────────────────────
//  Model signal handlers
// ─────────────────────────────────────────────────

void SoundView::onSelectionChanged(double, double)
{
	bool hasSpan = m_model->hasSpanSelection();
	m_zoom_sel_action->setEnabled(hasSpan);
	m_play_sel_action->setEnabled(hasSpan && hasSound());
	m_zero_crossing_action->setEnabled(m_model->hasSelection() && hasSound());
	// Clear annotation event info — it will be re-set by AnnotationView::onEventSelected
	// if the selection originated from an event click.
	m_annot_status_text.clear();
	updateStatusText();
}

void SoundView::onSelectionCleared()
{
	m_zoom_sel_action->setEnabled(false);
	m_play_sel_action->setEnabled(false);
	m_zero_crossing_action->setEnabled(false);
	m_annot_status_text.clear();
	updateStatusText();
}

void SoundView::onViewportChanged(double, double)
{
	updateStatusText();
}


// ─────────────────────────────────────────────────
//  Playback
// ─────────────────────────────────────────────────

void SoundView::onPlayWindow()
{
	if (!m_sound)
		return;

	if (m_was_playing && m_active_play_action == m_play_action && !m_player->paused())
	{
		// Currently playing via this button → pause.
		m_player->pause();
		m_playback_timer->stop();
		m_play_action->setIcon(Theme::icon(PLAY_ICON, ThemeRole::OnAccent));
		m_play_action->setToolTip(tr("Resume playback"));
		return;
	}

	if (m_was_playing && m_active_play_action == m_play_action && m_player->paused())
	{
		// Currently paused via this button → resume.
		m_player->resume();
		m_playback_timer->start();
		m_play_action->setIcon(Theme::icon(PAUSE_ICON, ThemeRole::OnAccent));
		m_play_action->setToolTip(tr("Pause playback"));
		return;
	}

	// Not playing (or playing from the other button) → start.
	if (m_was_playing)
		stopPlayback();

	startPlayback(m_play_action, m_model->windowStart(), m_model->windowEnd());
}

void SoundView::onPlaySelection()
{
	if (!m_sound)
		return;

	if (m_was_playing && m_active_play_action == m_play_sel_action && !m_player->paused())
	{
		// Currently playing selection → pause.
		m_player->pause();
		m_playback_timer->stop();
		m_play_sel_action->setIcon(Theme::icon(PLAY_SEL_ICON));
		m_play_sel_action->setToolTip(tr("Resume selection playback"));
		updateSelectionPlayState();
		return;
	}

	if (m_was_playing && m_active_play_action == m_play_sel_action && m_player->paused())
	{
		// Currently paused selection → resume.
		m_player->resume();
		m_playback_timer->start();
		m_play_sel_action->setIcon(Theme::icon(PAUSE_SEL_ICON));
		m_play_sel_action->setToolTip(tr("Pause selection playback"));
		updateSelectionPlayState();
		return;
	}

	// Not playing (or playing from the other button) → start.
	if (m_was_playing)
		stopPlayback();

	if (m_model->hasSpanSelection())
		startPlayback(m_play_sel_action, m_model->selectionStart(), m_model->selectionEnd());
	else if (m_model->hasPointSelection())
		startPlayback(m_play_sel_action, m_model->selectionStart(), m_model->windowEnd());
}

void SoundView::onPlayKey()
{
	if (!m_sound || !m_player)
		return;

	if (m_was_playing && !m_player->paused())
	{
		// Pause, whichever button started it (the button's handler pauses and updates its icon).
		if (m_active_play_action == m_play_action) onPlayWindow(); else onPlaySelection();
		return;
	}

	bool span = m_model->hasSpanSelection();
	QAction *source = span ? m_play_sel_action : m_play_action;
	double from = span ? m_model->selectionStart() : m_model->windowStart();
	double to = span ? m_model->selectionEnd() : m_model->windowEnd();

	if (m_was_playing && m_active_play_action == source && from == m_play_from && to == m_play_to)
	{
		// Paused on what Space would play: resume.
		if (source == m_play_action) onPlayWindow(); else onPlaySelection();
		return;
	}

	if (m_was_playing)
		stopPlayback();
	startPlayback(source, from, to);
}

void SoundView::onSelectionBandClicked()
{
	if (!m_sound || !m_player || !m_model->hasSpanSelection())
		return;

	bool playing_selection = m_was_playing && m_active_play_action == m_play_sel_action && !m_player->paused();
	if (m_was_playing)
		stopPlayback();
	if (!playing_selection)
		startPlayback(m_play_sel_action, m_model->selectionStart(), m_model->selectionEnd());
}

void SoundView::updateSelectionPlayState()
{
	if (!m_time_axis)
		return;
	bool playing = m_was_playing && m_player && !m_player->paused() && m_active_play_action
		&& m_active_play_action == m_play_sel_action;
	m_time_axis->setPlayingSelection(playing);
}

void SoundView::updateSpeedControl()
{
	auto &speed = PlaybackSpeed::instance();
	if (m_player)
		m_player->set_speed(speed.value());
	if (!m_speed_button)
		return;

	m_speed_button->setText(PlaybackSpeed::label(speed.value()));
	m_speed_button->setToolTip(speed.isNormal()
		? tr("Playback speed: normal (%1 slower, %2 faster)")
		      .arg(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft).toString(QKeySequence::NativeText),
		           QKeySequence(Qt::CTRL | Qt::Key_BracketRight).toString(QKeySequence::NativeText))
		: tr("Playback speed: %1, without changing the pitch (%2 slower, %3 faster)")
		      .arg(PlaybackSpeed::percent(speed.value()),
		           QKeySequence(Qt::CTRL | Qt::Key_BracketLeft).toString(QKeySequence::NativeText),
		           QKeySequence(Qt::CTRL | Qt::Key_BracketRight).toString(QKeySequence::NativeText)));
	// Tinted (QToolButton#speedButton[active="true"]) when playback is not at normal speed.
	bool active = !speed.isNormal();
	if (m_speed_button->property("active").toBool() != active)
	{
		m_speed_button->setProperty("active", active);
		m_speed_button->style()->unpolish(m_speed_button);
		m_speed_button->style()->polish(m_speed_button);
	}
	for (auto *action : m_speed_actions)
		action->setChecked(std::fabs(action->data().toDouble() - speed.value()) < 1e-6);
}

void SoundView::onStop()
{
	stopPlayback();
}

void SoundView::escape()
{
	stopPlayback();
}

void SoundView::startPlayback(QAction *source, double from, double to)
{
	if (!m_player)
		return;

	// Stop any ongoing playback.
	if (m_player->running())
		stopPlayback();

	m_active_play_action = source;
	m_play_from = from;
	m_play_to = to;
	m_player->play(from, to);

	// If the output device could not be opened (e.g. Bluetooth headphones that
	// reject the requested sample rate), report it instead of silently doing
	// nothing.
	if (m_player->has_error())
	{
		try { m_player->raise_error(); }
		catch (std::exception &e) {
			QMessageBox::warning(this, tr("Playback error"), QString::fromUtf8(e.what()));
		}
		m_active_play_action = nullptr;
		m_was_playing = false;
		return;
	}

	m_was_playing = true;

	if (source == m_play_action)
	{
		source->setIcon(Theme::icon(PAUSE_ICON, ThemeRole::OnAccent));
		source->setToolTip(tr("Pause playback"));
	}
	else
	{
		source->setIcon(Theme::icon(PAUSE_SEL_ICON));
		source->setToolTip(tr("Pause selection playback"));
	}

	m_playback_timer->start();
	updateSelectionPlayState();
}

void SoundView::stopPlayback()
{
	// Also called by the destructor, which can run on a partly constructed view: when a subclass's constructor throws
	// before initialize() (e.g. an AnnotationView whose annotation cannot be read), the toolbar and its actions do
	// not exist yet, and both m_active_play_action and m_play_action are null.
	if (m_playback_timer) m_playback_timer->stop();
	if (m_player) m_player->stop();
	if (m_model) m_model->clearPlayback();

	// Restore the icon on whichever button was active.
	if (!m_active_play_action)
	{
		// Nothing is playing.
	}
	else if (m_active_play_action == m_play_action)
	{
		m_play_action->setIcon(Theme::icon(PLAY_ICON, ThemeRole::OnAccent));
		m_play_action->setToolTip(tr("Play current window"));
	}
	else if (m_active_play_action == m_play_sel_action)
	{
		m_play_sel_action->setIcon(Theme::icon(PLAY_SEL_ICON));
		m_play_sel_action->setToolTip(tr("Play selection"));
	}

	m_active_play_action = nullptr;
	m_was_playing = false;
	updateSelectionPlayState();
}

void SoundView::onPlaybackTick()
{
	if (!m_player)
		return;

	if (!m_player->running())
	{
		// Playback has ended naturally.
		stopPlayback();
		return;
	}

	double t = m_player->currentPlaybackTime();
	m_model->setPlaybackTime(t);
}

void SoundView::keyPressEvent(QKeyEvent *event)
{
	switch (event->key())
	{
	case Qt::Key_Space:
		onPlayKey();
		break;
	case Qt::Key_Escape:
		onStop();
		break;
	case Qt::Key_Left:
		m_model->moveBackward();
		break;
	case Qt::Key_Right:
		m_model->moveForward();
		break;
	case Qt::Key_Plus:
	case Qt::Key_Equal: // unshifted + on most keyboards
		m_model->zoomIn();
		break;
	case Qt::Key_Minus:
		m_model->zoomOut();
		break;
	default:
		View::keyPressEvent(event);
		break;
	}
}

void SoundView::onChannelAction(QAction *action)
{
	if (!m_sound)
		return;

	int channel = action->data().toInt();
	bool show = action->isChecked();

	if (channel == 0)
	{
		// Averaging replaces the channels by their average, and turning it off brings all of them back.
		m_show_average = show;
		m_visible_channels.clear();
		for (int c = 1; !show && c <= m_sound->nchannel(); c++)
			m_visible_channels.push_back(c);

		// setChecked() does not trigger the group, so this does not come back here.
		for (auto *other : action->actionGroup()->actions())
		{
			if (other != action)
				other->setChecked(!show);
		}
	}
	else if (show)
	{
		// The view shows either the average or channels, never both: picking a channel while the average is shown
		// replaces the average by that channel.
		if (m_show_average)
		{
			m_show_average = false;
			for (auto *other : action->actionGroup()->actions())
			{
				if (other->data().toInt() == 0)
					other->setChecked(false);
			}
		}

		if (std::find(m_visible_channels.begin(), m_visible_channels.end(), channel) == m_visible_channels.end())
		{
			m_visible_channels.push_back(channel);
			std::sort(m_visible_channels.begin(), m_visible_channels.end());
		}
	}
	else
	{
		// Guard: don't allow unchecking everything.
		if (m_visible_channels.size() == 1 && m_visible_channels.front() == channel)
		{
			QMessageBox::warning(this, tr("Channel selection"),
				tr("At least one channel must be visible."));
			action->setChecked(true);
			return;
		}

		m_visible_channels.erase(
			std::remove(m_visible_channels.begin(), m_visible_channels.end(), channel),
			m_visible_channels.end());
	}

	updatePlotVisibility();
}

std::vector<int> SoundView::visibleChannels() const
{
	return m_show_average ? std::vector<int>{0} : m_visible_channels;
}

QString SoundView::channelLabel(int channel) const
{
	return channel == 0 ? tr("Average of all channels") : tr("Channel %1").arg(channel);
}

} // namespace phonometrica
