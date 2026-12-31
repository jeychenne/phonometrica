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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The export_figure() script function: a figure of a sound or annotation (the same as the Export figure      *
 *          dialog makes) written to a PDF, SVG, PNG or TIFF file, its content and style given in an options Table.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <memory>
#include <QPainter>
#include <phon/runtime.hpp>
#include <phon/application/bindings.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/gui/signal_figure.hpp>

namespace phonometrica {

namespace {

QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

// Options of export_figure(). Keys that are not given keep their default; the defaults do not depend on the
// interface's remembered style, so that a script makes the same figure on every machine.
//
//   t1, t2              time range in seconds (default: the whole file)
//   panels              list of "waveform", "spectrogram", "pitch", "intensity" (default: waveform and spectrogram)
//   channel             0 for the average of the channels, else 1..n (default: 1)
//   layers               list of layer numbers, top to bottom (default: all the layers of an annotation)
//   project             project layer anchors onto the signal panels (default: true)
//   continuous          one anchor line from the top panel down to the layer (default: false)
//   anchor_style      "dash", "dot" or "solid"
//   anchor_width      in points
//   layer_names          show layer names (default: true)
//   layer_height         relative to a signal panel
//   formants            formant dots on the spectrogram
//   pitch_overlay       pitch contour on the spectrogram, with an axis on the right
//   pulses              glottal pulses on the waveform
//   pitch_scale         "linear", "log" or "semitones" (re 100 Hz)
//   pitch_dots          draw pitch as dots
//   y_labels            "ticks" or "ends"
//   time_labels         "ticks" or "ends"
//   relative_time       start the time axis at 0
//   width, height       in cm (default: 16 × 10)
//   font, font_size     family name and size in points
//   dpi                 resolution of PNG and TIFF files, and of the spectrogram
//   colour              colour instead of greyscale
//   title
void parseOptions(Isolate &iso, const Table &tab, SignalFigureSpec &spec, std::vector<FigurePanelKind> &kinds,
                  int &channel, std::vector<intptr_t> &layers, bool &layers_given, FigurePanel &panel_options)
{
	auto key_of = [&](const Variant &k) -> String {
		try { return k.to<String>(); }
		catch (std::exception &) { iso.raise(String("[Type error] export_figure options Table: keys must be strings"), 0); }
	};
	auto fail = [&](const String &key, const char *expected) {
		iso.raise(String::format("[Value error] export_figure option \"%s\": expected %s", key.data(), expected), 0);
	};
	auto number = [&](const String &key, const Variant &v) -> double {
		try { return v.to<double>(); } catch (std::exception &) { fail(key, "a number"); }
		return 0;
	};
	auto boolean = [&](const String &key, const Variant &v) -> bool {
		try { return v.to<bool>(); } catch (std::exception &) { fail(key, "true or false"); }
		return false;
	};
	auto string = [&](const String &key, const Variant &v) -> String {
		try { return v.to<String>(); } catch (std::exception &) { fail(key, "a string"); }
		return String();
	};
	auto list = [&](const String &key, const Variant &v) -> List {
		try { return v.to<List>(); } catch (std::exception &) { fail(key, "a List"); }
		return List();
	};

	List keys = tab.keys();
	for (intptr_t n = 1; n <= keys.size(); n++)
	{
		Variant k = keys.get(n);
		const String key = key_of(k);
		const Variant v = tab.get(k);

		if (key == "t1") spec.t1 = number(key, v);
		else if (key == "t2") spec.t2 = number(key, v);
		else if (key == "channel") channel = int(number(key, v));
		else if (key == "panels")
		{
			kinds.clear();
			List names = list(key, v);
			for (intptr_t i = 1; i <= names.size(); i++)
			{
				String name = string(key, names.get(i));
				if (name == "waveform") kinds.push_back(FigurePanelKind::Waveform);
				else if (name == "spectrogram") kinds.push_back(FigurePanelKind::Spectrogram);
				else if (name == "pitch") kinds.push_back(FigurePanelKind::Pitch);
				else if (name == "intensity") kinds.push_back(FigurePanelKind::Intensity);
				else fail(key, "\"waveform\", \"spectrogram\", \"pitch\" or \"intensity\"");
			}
		}
		else if (key == "layers")
		{
			layers.clear();
			layers_given = true;
			List numbers = list(key, v);
			for (intptr_t i = 1; i <= numbers.size(); i++)
				layers.push_back(intptr_t(number(key, numbers.get(i))));
		}
		else if (key == "project") spec.project_anchors = boolean(key, v);
		else if (key == "continuous") spec.continuous_anchors = boolean(key, v);
		else if (key == "anchor_style")
		{
			String style = string(key, v);
			if (style == "dash") spec.anchor_style = Qt::DashLine;
			else if (style == "dot") spec.anchor_style = Qt::DotLine;
			else if (style == "solid") spec.anchor_style = Qt::SolidLine;
			else fail(key, "\"dash\", \"dot\" or \"solid\"");
		}
		else if (key == "anchor_width") spec.anchor_width = std::clamp(number(key, v), 0.1, 4.0);
		else if (key == "layer_names") spec.layer_names = boolean(key, v);
		else if (key == "layer_height") spec.layer_height = std::clamp(number(key, v), 0.1, 2.0);
		else if (key == "formants") panel_options.formants = boolean(key, v);
		else if (key == "pitch_overlay") panel_options.pitch_overlay = boolean(key, v);
		else if (key == "pulses") panel_options.pulses = boolean(key, v);
		else if (key == "pitch_dots") panel_options.pitch_dots = boolean(key, v);
		else if (key == "pitch_scale")
		{
			String scale = string(key, v);
			if (scale == "linear") panel_options.pitch_scale = PitchScale::Linear;
			else if (scale == "log") panel_options.pitch_scale = PitchScale::Log;
			else if (scale == "semitones") panel_options.pitch_scale = PitchScale::Semitones;
			else fail(key, "\"linear\", \"log\" or \"semitones\"");
		}
		else if (key == "y_labels" || key == "time_labels")
		{
			String mode = string(key, v);
			if (mode != "ticks" && mode != "ends") fail(key, "\"ticks\" or \"ends\"");
			(key == "y_labels" ? spec.y_ends_only : spec.time_ends_only) = (mode == "ends");
		}
		else if (key == "relative_time") spec.relative_time = boolean(key, v);
		else if (key == "width") spec.width_cm = std::clamp(number(key, v), 2.0, 100.0);
		else if (key == "height") spec.height_cm = std::clamp(number(key, v), 2.0, 100.0);
		else if (key == "font") spec.font_family = toQString(string(key, v));
		else if (key == "font_size") spec.font_size = std::clamp(number(key, v), 4.0, 36.0);
		else if (key == "dpi") spec.dpi = std::clamp(int(number(key, v)), 72, 2400);
		else if (key == "colour" || key == "color") spec.colour = boolean(key, v);
		else if (key == "title") spec.title = toQString(string(key, v));
		else
		{
			iso.raise(String::format("[Value error] export_figure options: unknown key \"%s\". Supported keys: \"t1\", "
			    "\"t2\", \"panels\", \"channel\", \"layers\", \"project\", \"continuous\", \"anchor_style\", "
			    "\"anchor_width\", \"layer_names\", \"layer_height\", \"formants\", \"pitch_overlay\", \"pulses\", "
			    "\"pitch_scale\", \"pitch_dots\", \"y_labels\", \"time_labels\", \"relative_time\", \"width\", "
			    "\"height\", \"font\", \"font_size\", \"dpi\", \"color\", \"title\".", key.data()), 0);
		}
	}
}

// Complete the description of a figure (its style is given) with the options, and compute its data.
void prepareFigure(Isolate &iso, Sound &sound, Annotation *annot, const Table *options, SignalFigureSpec &spec, SignalFigureData &data)
{
	bindings::guarded(iso, [&] { sound.open(); if (annot) annot->open(); return 0; });

	spec.t1 = 0;
	spec.t2 = sound.duration();
	std::vector<FigurePanelKind> kinds{FigurePanelKind::Waveform, FigurePanelKind::Spectrogram};
	int channel = 1;
	std::vector<intptr_t> layers;
	bool layers_given = false;
	FigurePanel panel_options;
	if (options)
		parseOptions(iso, *options, spec, kinds, channel, layers, layers_given, panel_options);

	if (!(spec.t1 >= 0 && spec.t2 <= sound.duration() + 1e-9 && spec.t2 > spec.t1))
		iso.raise(String::format("[Value error] export_figure: invalid time range [%g, %g] (the sound lasts %g s)",
		                         spec.t1, spec.t2, sound.duration()), 0);
	if (channel < 0 || channel > sound.nchannel())
		iso.raise(String::format("[Index error] export_figure: no channel %d (the sound has %d)", channel,
		                         sound.nchannel()), 0);

	for (auto kind : kinds)
	{
		FigurePanel panel = panel_options;
		panel.kind = kind;
		panel.channel = channel;
		panel.weight = (kind == FigurePanelKind::Spectrogram) ? 1.5 : 1;
		spec.panels.push_back(panel);
	}

	if (annot)
	{
		const intptr_t nlayer = annot->layer_count();
		if (!layers_given)
		{
			for (intptr_t i = 1; i <= nlayer; i++)
				layers.push_back(i);
		}
		for (intptr_t number : layers)
		{
			if (number < 1 || number > nlayer)
				iso.raise(String::format("[Index error] export_figure: no layer %ld (the annotation has %ld)",
				                         (long) number, (long) nlayer), 0);
			FigureLayer layer;
			layer.index = number - 1;
			spec.layers.push_back(layer);
		}
	}

	if (spec.visiblePanelCount() + spec.visibleLayerCount() == 0)
		iso.raise(String("[Value error] export_figure: nothing to draw (no panels and no layers)"), 0);

	bindings::guarded(iso, [&] {
		data.panels = computeFigurePanels(sound, spec, FigureAnalysisSettings::fromSettings(sound));
		if (annot)
			data.layers = extractFigureLayers(*annot, spec);
		return 0;
	});
	for (auto &panel : data.panels)
	{
		if (!panel.error.isEmpty())
			iso.raise(String::format("[Runtime error] export_figure: %s", panel.error.toUtf8().constData()), 0);
	}
}

void exportFigure(Isolate &iso, Sound &sound, Annotation *annot, const String &path, const Table *options)
{
	FigureFormat format;
	const QString qpath = toQString(path);
	QString error;
	if (!figureFormatFromPath(qpath, format, &error))
		iso.raise(String::format("[Value error] export_figure: %s", error.toUtf8().constData()), 0);

	SignalFigureSpec spec;
	SignalFigureData data;
	prepareFigure(iso, sound, annot, options, spec, data);
	if (!saveFigure(qpath, signalFigure(spec, data), &error))
		iso.raise(String::format("[Runtime error] export_figure: %s", error.toUtf8().constData()), 0);
}

} // namespace

Figure scriptSignalFigure(Isolate &iso, Sound &sound, Annotation *annot, const Table *options, QSizeF size,
                          const SignalFigureStyle &style)
{
	if (options)
	{
		const List keys = options->keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			const Variant key = keys.get(n);
			if (!key.is<String>()) continue;   // an error below
			const String name = key.to<String>();
			if (name == "width" || name == "height" || name == "dpi")
				iso.raise(String::format("[Value error] export_figure: the option \"%s\" is that of the whole page", name.data()), 0);
		}
	}
	auto spec = std::make_shared<SignalFigureSpec>();
	auto data = std::make_shared<SignalFigureData>();
	if (!style.font.isEmpty()) spec->font_family = style.font;
	spec->font_size = style.font_size;
	spec->dpi = style.dpi;

	spec->letter = style.letter;

	// The line of the title is lower in a plot (see PlotWidget): the figure is moved to align the letters of a row.
	const double shift = style.letter.isEmpty() ? 0 : std::round(style.font_size * 0.6);
	spec->width_cm = size.width() / 72 * 2.54;
	spec->height_cm = (size.height() - shift) / 72 * 2.54;
	prepareFigure(iso, sound, annot, options, *spec, *data);

	Figure figure = signalFigure(*spec, *data);
	figure.size = size;
	figure.paint = [spec, data, shift, paint = std::move(figure.paint)](QPainter &p) {
		p.translate(0, shift);
		paint(p);
	};
	return figure;
}

void registerSignalFigureFunctions(Runtime &rt)
{
	rt.add_function("export_figure", [](Isolate &iso, Sound &sound, const String &path) {
		exportFigure(iso, sound, nullptr, path, nullptr);
	});
	rt.add_function("export_figure", [](Isolate &iso, Sound &sound, const String &path, const Table &options) {
		exportFigure(iso, sound, nullptr, path, &options);
	});
	rt.add_function("export_figure", [](Isolate &iso, Annotation &annot, const String &path) {
		annot.open();
		if (!annot.has_sound())
			iso.raise(String("[Value error] export_figure: the annotation is not bound to a sound"), 0);
		exportFigure(iso, *annot.sound(), &annot, path, nullptr);
	});
	rt.add_function("export_figure", [](Isolate &iso, Annotation &annot, const String &path, const Table &options) {
		annot.open();
		if (!annot.has_sound())
			iso.raise(String("[Value error] export_figure: the annotation is not bound to a sound"), 0);
		exportFigure(iso, *annot.sound(), &annot, path, &options);
	});
}

} // namespace phonometrica
