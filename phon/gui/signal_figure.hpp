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
 * Purpose: Publication figures of a sound or annotation view: the description of a figure (time range, signal panels, *
 *          annotation layers, style), the data computed for it at the output resolution, and a renderer that paints   *
 *          it with QPainter in points, shared by the preview and the PDF, SVG, PNG and TIFF exports.                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_FIGURE_HPP
#define PHONOMETRICA_SIGNAL_FIGURE_HPP

#include <vector>
#include <QImage>
#include <QString>
#include <QStringList>
#include <phon/runtime.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/signal_analysis.hpp>
#include <phon/gui/figure_export.hpp>

class QPainter;
class QMimeData;

namespace phonometrica {

class Runtime;

enum class FigurePanelKind
{
	Waveform,
	Spectrogram,
	Pitch,
	Intensity
};

enum class PitchScale
{
	Linear,    // Hz
	Log,       // Hz on a logarithmic axis
	Semitones  // semitones re 100 Hz
};

// A signal panel: one kind of plot for one channel.
struct FigurePanel
{
	FigurePanelKind kind = FigurePanelKind::Waveform;
	int channel = 1;           // 0 = average of all channels, else 1..nchannel
	bool visible = true;
	double weight = 1;         // relative height
	bool auto_range = true;    // otherwise the y axis spans [y_min, y_max]
	double y_min = 0;
	double y_max = 0;

	// Overlays and styles that only apply to some kinds of panels.
	bool formants = false;        // spectrogram: formant tracks as dots
	bool pitch_overlay = false;   // spectrogram: pitch contour, with its own axis on the right
	bool pulses = false;          // waveform: glottal pulses
	PitchScale pitch_scale = PitchScale::Linear; // pitch panel, and the pitch overlay of a spectrogram
	bool pitch_dots = false;      // pitch drawn as dots (one per frame) instead of a line

	bool sameContent(const FigurePanel &other) const { return kind == other.kind && channel == other.channel; }

	// The panel's name in the dialog, e.g. "Spectrogram (channel 2)".
	QString name(int nchannel) const;
	// Titles of the y axis, from the longest to the shortest: the renderer uses the first that fits the panel.
	static QStringList axisTitles(FigurePanelKind kind, PitchScale scale = PitchScale::Linear);
};

// An annotation layer shown under the signal panels.
struct FigureLayer
{
	intptr_t index = 0;  // 0-based index of the annotation layer
	bool visible = true;
	bool project = true; // draw its anchors across the signal panels
};

struct SignalFigureSpec
{
	// ── Content (taken from the view each time) ──
	double t1 = 0;
	double t2 = 0;
	bool relative_time = false; // the time axis starts at 0 instead of t1
	bool time_ends_only = false; // label only the start and end of the time axis
	std::vector<FigurePanel> panels; // top to bottom
	std::vector<FigureLayer> layers;   // below the signal panels, top to bottom

	// ── Style (remembered between sessions, see loadStyle/saveStyle) ──
	double width_cm = 16;
	double height_cm = 10;
	bool inches = false;            // unit shown in the dialog (sizes are always kept in cm)
	QString font_family;            // empty = defaultFontFamily()
	double font_size = 10;          // pt
	bool y_ends_only = false;       // label only the ends of the y axes (and zero for a waveform), as Praat does
	int dpi = 300;                  // raster output, and the spectrogram's resolution in vector output
	bool colour = false;            // greyscale by default
	double layer_height = 0.35;      // height of a layer relative to a signal panel of weight 1
	bool layer_names = true;         // layer names in the left margin
	bool project_anchors = true;   // draw the anchors of the layers ticked "project" across the signal panels
	Qt::PenStyle anchor_style = Qt::DashLine;
	double anchor_width = 0.5;    // pt
	bool continuous_anchors = false; // one line from the top panel down to the layer, instead of one per panel
	QString title;                  // not remembered
	QString letter;                 // such as "(a)", at the start of the line of the title; not remembered

	double widthPt() const { return width_cm / 2.54 * 72; }
	double heightPt() const { return height_cm / 2.54 * 72; }
	QString fontFamily() const { return font_family.isEmpty() ? defaultFontFamily() : font_family; }

	int visiblePanelCount() const;
	int visibleLayerCount() const;

	static QString defaultFontFamily();

	void loadStyle();
	void saveStyle() const;
};

// The analysis settings a figure uses: those of the views, read on the GUI thread.
struct FigureAnalysisSettings
{
	SpectrogramParams spectrogram;
	PitchParams pitch;
	IntensityParams intensity;
	FormantTrackingParams formants;

	static FigureAnalysisSettings fromSettings(const Sound &sound);
};

// A sampled contour: value k is at time first_time + k * step; NaN breaks the line.
struct FigureTrack
{
	double first_time = 0;
	double step = 0;
	std::vector<float> values;
};

// What a signal panel shows, computed for the figure's range and size.
struct FigurePanelData
{
	FigurePanelKind kind = FigurePanelKind::Waveform;
	int channel = 1;
	bool ready = false;
	QString error;

	// Waveform: the samples themselves when there are few enough to draw one by one, else the range (`lo`, `hi`) of
	// the signal in each of `lo.size()` columns evenly spread over the time range.
	FigureTrack samples;
	std::vector<float> lo, hi;

	// Spectrogram: time left to right over the range, frequency from 0 (bottom) to max_freq (top), in the colours
	// of the palette.
	Matrix<double> raster;
	double raster_min_dB = 0;
	double raster_max_dB = 0;
	int dynamic_range = 70;
	double max_freq = 0;
	// The raster in the colours of a palette, made when the figure is painted (see renderSignalFigure).
	mutable QImage image;
	mutable int image_colormap = -1;

	// Spectrogram overlays: one track per formant (F1 first), and the pitch contour in `track`.
	std::vector<FigureTrack> formant_tracks;

	// Waveform overlay: times of the glottal pulses.
	std::vector<double> pulses;

	// Pitch and intensity (and the pitch overlay of a spectrogram).
	FigureTrack track;

	// The range of the pitch overlay of a spectrogram (Hz).
	double overlay_min = 0;
	double overlay_max = 0;

	// The y range when the panel is in automatic mode.
	double auto_min = 0;
	double auto_max = 1;
};

struct FigureLayerData
{
	struct Item
	{
		double start;
		double end;
		QString text;
	};

	QString name;
	bool instants = false;
	std::vector<Item> items; // events overlapping the time range
};

struct SignalFigureData
{
	std::vector<FigurePanelData> panels; // one per visible panel of the spec, in order
	std::vector<FigureLayerData> layers;   // one per visible layer of the spec, in order
};

// Data of the visible signal panels, computed at the resolution of the figure. Slow (pitch tracking, FFTs): meant to
// run on a worker thread. It only reads the sound, whose samples do not change.
std::vector<FigurePanelData> computeFigurePanels(Sound &sound, const SignalFigureSpec &spec,
                                                 const FigureAnalysisSettings &settings);

// Placeholders for the visible panels, drawn as "Computing..." until the data arrives.
std::vector<FigurePanelData> pendingFigurePanels(const SignalFigureSpec &spec, const FigureAnalysisSettings &settings,
                                                 double nyquist);

// Events of the visible layers within the range. Fast; must run on the GUI thread, since the annotation may be edited.
std::vector<FigureLayerData> extractFigureLayers(const Annotation &annot, const SignalFigureSpec &spec);

// Whether the signal data of `a` can be reused for `b`: same range and panels, and, when `resolution` is true, same
// size and resolution (data computed for another size can still be drawn, only less finely).
bool sameFigureData(const SignalFigureSpec &a, const SignalFigureSpec &b, bool resolution = true);

// Paint the figure. The painter's coordinates must be in points, with (0, 0) at the top left corner of the figure,
// which is spec.widthPt() × spec.heightPt().
void renderSignalFigure(QPainter &painter, const SignalFigureSpec &spec, const SignalFigureData &data);

// The figure as something that can be saved (see figure_export.hpp). It refers to `spec` and `data`.
Figure signalFigure(const SignalFigureSpec &spec, const SignalFigureData &data);

// The figure as a raster image (at spec.dpi) and as SVG, for the clipboard.
QMimeData *signalFigureMimeData(const SignalFigureSpec &spec, const SignalFigureData &data);

// The figure of a sound, or of an annotation of this sound, with the options of export_figure(), for a page of the given
// size in points. It keeps its data. Errors are raised in the script.
struct SignalFigureStyle
{
	QString font;            // the default font of the figure; empty: that of figures
	double font_size = 10;   // the default size of its text
	int dpi = 300;
	QString letter;          // such as "(a)", at its top left
};
Figure scriptSignalFigure(Isolate &iso, Sound &sound, Annotation *annot, const Table *options, QSizeF size,
                          const SignalFigureStyle &style);

// The export_figure() script function (see signal_figure_script.cpp).
void registerSignalFigureFunctions(Runtime &rt);

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_FIGURE_HPP
