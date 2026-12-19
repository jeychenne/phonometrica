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
 * Purpose: View for sound files. Displays toolbar, waveforms (one per channel + average), and a wavebar for           *
 *          navigation. This is the base upon which AnnotationView will build later.                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SOUND_VIEW_HPP
#define PHONOMETRICA_SOUND_VIEW_HPP

#include <vector>
#include <memory>
#include <QToolBar>
#include <QToolButton>
#include <QLabel>
#include <QTimer>
#include <QMenu>
#include <QActionGroup>
#include <QFrame>
#include <QPointer>
#include <QVBoxLayout>
#include <phon/gui/view.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/gui/time_axis_widget.hpp>
#include <phon/gui/y_axis_widget.hpp>
#include <phon/application/sound.hpp>

namespace phonometrica {

enum class SpectrumDisplayMode;

class AudioPlayer;
class WaveformWidget;
class SpectrogramWidget;
class PitchWidget;
class IntensityWidget;
class WaveBar;
class Annotation;
struct SignalFigureSpec;
class SignalFigureDialog;

class SoundView : public View
{
	Q_OBJECT

public:

	SoundView(const Handle<Sound> &sound, QWidget *parent = nullptr);

	~SoundView() override;

	QString label() const override;
	String path() const override;
	QString helpAnchor() const override { return QStringLiteral("sound"); }

	// Escape (claimed by MainWindow for the whole window): stop playing.
	void escape() override;

	Handle<Sound> sound() const { return m_sound; }

	// False for an annotation that is not bound to a sound file: the view then shows its layers only, over the time
	// they span, and the commands that need the sound (playback, plots, measurements, figures) are disabled.
	bool hasSound() const { return bool(m_sound); }

	// Open the Anonymize dialog for this sound, with the selection and (in an annotation view) the focused layer.
	void anonymize() { onAnonymize(); }

	// One-line description of the sound, e.g. "maison_01.wav · 16 kHz · mono · 12.40 s".
	QString soundSummary() const;

	// Pitch, formants and intensity on the first visible channel (used by the inspector): at t1 when t1 == t2 (a
	// point), else means over [t1, t2], a span shorter than 30 ms being widened to 30 ms around its centre. Values
	// that cannot be measured are NaN.
	struct Measurement
	{
		double t1 = 0;
		double t2 = 0;
		bool point = false;
		int channel = 1;
		double pitch;
		double intensity;
		std::vector<double> formants;
	};
	Measurement measure(double t1, double t2) const;

	// Re-read the analysis settings in every plot and redraw (after the inspector changed them).
	void applyAnalysisSettings();
	TimeModel *timeModel() const { return m_model; }
	// What the view shows of the sound's channels: either their average, as {0}, or some of the channels (1..N, in
	// display order).
	std::vector<int> visibleChannels() const;

signals:

	// The user asked for the analysis settings: show the inspector's Signal tab, at `section` (an
	// InspectorPanel::SignalSection).
	void signalSettingsRequested(int section);

	// The user asked to find the silences in the sound of the view, or to transcribe it.
	void findSilencesRequested(const Handle<Sound> &sound);
	void transcribeRequested(const Handle<Sound> &sound);

	// The user asked to bind a sound file to the annotation shown without one.
	void bindSoundRequested();

protected:

	// Subclasses that override addAnnotationLayers/addAnnotationToolbar must pass
	// DeferInit to the SoundView constructor, then call initialize() at the end of
	// their own constructor (after the vtable is fully constructed).
	enum DeferInit { Deferred };
	SoundView(const Handle<Sound> &sound, DeferInit, QWidget *parent = nullptr);

	// The same, for a view that may have no sound (an annotation not bound to one): `duration` is then the length of
	// the time axis.
	SoundView(const Handle<Sound> &sound, double duration, DeferInit, QWidget *parent = nullptr);

	// Completes the UI setup. Called automatically by the public constructor, or
	// manually by subclasses that used the deferred constructor.
	void initialize();

	// Subclass hook: AnnotationView will add annotation layers here.
	virtual void addAnnotationLayers(QLayout *layout) {}

	// Subclass hook: AnnotationView will add annotation-specific toolbar actions here.
	virtual void addAnnotationToolbar(QToolBar *toolbar) {}

	// Hook to add actions at the very start of the toolbar (the annotation view's Save button: Save is always first).
	virtual void addLeadingActions(QToolBar *toolbar) { Q_UNUSED(toolbar); }

	// Hook to add edit tools (e.g. the annotation edit mode) after the zoom buttons.
	virtual void addEditTools(QToolBar *toolbar) { Q_UNUSED(toolbar); }

	// Show or hide the text of labelled toolbar buttons (segments, Display, Measure) so the toolbar fits the width.
	void updateToolbarDensity();

	void resizeEvent(QResizeEvent *event) override;

	void showEvent(QShowEvent *event) override;

	// Subclass hook: AnnotationView adds layer visibility entries to the Display menu.
	virtual void addDisplayMenuEntries(QMenu *menu) { Q_UNUSED(menu); }

	void keyPressEvent(QKeyEvent *event) override;

	// Ctrl+wheel anywhere in the view (lanes, rulers, axis labels, overview) zooms in or out (see the constructor).
	bool eventFilter(QObject *watched, QEvent *event) override;

	// Accessor for subclasses (AnnotationView registers layer widgets here).
	YAxisWidget *yAxis() const { return m_y_axis; }

	// Annotation status text shown at the end of the status bar (e.g. "Layer 2 / Event 5").
	void setAnnotationStatus(const QString &text);
	void clearAnnotationStatus();

	// Content of a figure of this view (signal panels, and tiers in an annotation view), for "Export figure".
	virtual void fillFigureSpec(SignalFigureSpec &spec) const;
	// The annotation shown with the sound, if any.
	virtual Handle<Annotation> figureAnnotation() const;

	// The focused layer of the annotation (0-based), or -1 (offered first by Anonymize).
	virtual intptr_t currentLayerIndex() const { return -1; }

	// Subclass hook: AnnotationView creates an anchor on the focused layer.
	// Called when the user Ctrl+Clicks on a sound widget.
	virtual void onAnchorRequested(double /*time*/) {}

private slots:

	void onViewAll();
	void onZoomIn();
	void onZoomOut();
	void onZoomToSelection();
	void onGoToTime();
	void onMoveForward();
	void onMoveBackward();
	void onToggleMouseTracking(bool checked);
	void onToggleWaveform(bool checked);
	void onToggleSpectrogram(bool checked);
	void onViewSpectralSlice(SpectrumDisplayMode mode);
	void onViewSpectralMoments();
	void onToggleIntensity(bool checked);
	void onToggleFormants(bool checked);
	void onTogglePitch(bool checked);
	void onPitchPlacementChanged(QAction *action);
	void onToggleGlottalPulses(bool checked);
	void onVoiceReport();
	void onExportFigure();
	void onAnonymize();
	void onSelectWindow();

	// Move the cursor (point selection) to the nearest zero crossing, or both edges of a span selection to theirs.
	void onMoveToZeroCrossing();
	void onGetFormants();
	void onGetMeanFormants();
	void onGetPitch();
	void onGetMeanPitch();
	void onGetIntensity();
	void onGetMeanIntensity();
	void onGetSpectralLevel();
	void onGetH1H2();
	void onGetMeanH1H2();
	void onScalingChanged(QAction *action);
	void onSelectionChanged(double t1, double t2);
	void onSelectionCleared();
	void onViewportChanged(double start, double end);
	void onChannelAction(QAction *action);

	// Playback
	void onPlayWindow();
	void onPlaySelection();
	void onStop();
	// Space bar: pause if something is playing, otherwise play the selection if there is a time span, or the visible
	// window. A playback paused on that same span or window is resumed instead. (Escape stops.)
	void onPlayKey();
	// Click on the selection band of the time axis: play the selection from its start, or stop it if it is playing.
	void onSelectionBandClicked();
	void onPlaybackTick();

	// Y-axis readout from child widgets
	void onYValueDescription(const QString &text);

private:

	void setupUi();
	void createToolBar();
	void createWaveforms(QVBoxLayout *layout);
	void createSpectrograms(QVBoxLayout *layout);
	void createPitchTracks(QVBoxLayout *layout);
	void createIntensityTracks(QVBoxLayout *layout);
	QFrame *createSeparator();
	void updatePlotVisibility();
	// The pitch is drawn over the spectrogram (and not in its own track): it is shown, placed there, and there is a
	// spectrogram to draw it on.
	bool pitchOverSpectrogram() const { return m_show_pitch && m_pitch_overlay && m_show_spectrogram; }
	void updateTopPlot();
	void updateStatusText();
	void startPlayback(QAction *source, double from, double to);
	void stopPlayback();
	// Tell the time axis whether the selection is being played (and not paused), for the icon on its selection band.
	void updateSelectionPlayState();

	Handle<Sound> m_sound;
	TimeModel *m_model;

	QToolBar *m_toolbar = nullptr;
	TimeAxisWidget *m_time_axis = nullptr;
	YAxisWidget *m_y_axis = nullptr;
	class QScrollArea *m_scroll_area = nullptr;

	WaveBar *m_wavebar = nullptr;

	// Channel 0 = average, channels 1..N = individual.
	std::vector<WaveformWidget *> m_waveforms;

	// One spectrogram per channel (same indexing as waveforms).
	std::vector<SpectrogramWidget *> m_spectrograms;

	// One pitch track per channel (same indexing as waveforms).
	std::vector<PitchWidget *> m_pitches;

	// One intensity track per channel (same indexing as waveforms).
	std::vector<IntensityWidget *> m_intensities;

	// Separator lines: one per widget (same indexing). Each line follows its widget in the layout.
	std::vector<QFrame *> m_wave_lines;
	std::vector<QFrame *> m_spectrogram_lines;
	std::vector<QFrame *> m_pitch_lines;
	std::vector<QFrame *> m_intensity_lines;

	// How a measurement names a channel in the output panel (see visibleChannels).
	QString channelLabel(int channel) const;

	// Track which channels are visible (1..N, sorted): none while the average is shown (m_show_average), since the
	// view shows either the average or channels.
	std::vector<int> m_visible_channels;
	bool m_show_average = false;
	bool m_show_waveform = true;
	bool m_show_spectrogram = false;
	bool m_show_pitch = false;
	// Where the pitch is drawn when it is shown: over the spectrogram, or (false) in a track of its own. See
	// pitchOverSpectrogram().
	bool m_pitch_overlay = false;
	bool m_show_intensity = false;
	bool m_show_formants = false;
	bool m_show_glottal_pulses = false;

	QAction *m_zoom_sel_action = nullptr;
	QAction *m_zero_crossing_action = nullptr;
	QAction *m_play_sel_action = nullptr;
	QAction *m_play_action = nullptr;

	// Toolbar commands that need the sound: disabled in a view without one (see disableSoundCommands).
	QList<QAction *> m_sound_actions;
	QList<QWidget *> m_sound_widgets;

	// Without a sound: disable the commands that need it, with a tooltip that says why.
	void disableSoundCommands();

	// Without a sound: the strip that says so, in place of the overview, with a button to bind a sound file.
	QWidget *createNoSoundBar();

	// Without a sound: a horizontal scroll bar over the whole duration, in place of the overview.
	class QScrollBar *createTimeScrollBar();

	// Playback speed (PlaybackSpeed, shared by all views): the button in the transport group and its menu's speeds.
	QToolButton *m_speed_button = nullptr;
	QList<QAction *> m_speed_actions;

	// Show the current speed on the button (tinted when it is not normal) and in its menu, and give it to the player.
	void updateSpeedControl();

	// Waveform menu: show toggle + channel actions.
	QAction *m_show_wave_action = nullptr;

	// Spectrogram menu: show toggle.
	QAction *m_show_spectrogram_action = nullptr;

	// Intensity menu: show toggle.
	QAction *m_show_intensity_action = nullptr;

	// Pitch menu: show toggle, and where the pitch is drawn (track or spectrogram).
	QAction *m_show_pitch_action = nullptr;
	QAction *m_pitch_track_action = nullptr;
	QAction *m_pitch_overlay_action = nullptr;

	// Mouse tracking: toolbar toggle.
	QAction *m_track_mouse_action = nullptr;

	// Formant menu: show toggle.
	QAction *m_show_formants_action = nullptr;

	// Voice quality menu: show toggle for glottal pulses (HNR track and
	// voice-report dialog land in follow-up commits).
	QAction *m_show_glottal_pulses_action = nullptr;

	// Audio playback
	std::unique_ptr<AudioPlayer> m_player;
	QTimer *m_playback_timer = nullptr;
	bool m_was_playing = false;
	QAction *m_active_play_action = nullptr;
	// Time range of the current (possibly paused) playback.
	double m_play_from = 0, m_play_to = 0;

	// Y-axis readout text from the widget under the cursor.
	QString m_y_value_text;

	// Annotation event info text (e.g. "Layer 2 / Event 5").
	QString m_annot_status_text;

	// The figure dialog, while it is open.
	QPointer<SignalFigureDialog> m_figure_dialog;

	// Non-modal, Praat-style settings dialogs. Kept as QPointers so they
	// auto-null when closed (all four are created with WA_DeleteOnClose).
	// Re-opening while a dialog is visible raises the existing one instead
	// of creating a second.
};

} // namespace phonometrica

#endif // PHONOMETRICA_SOUND_VIEW_HPP
