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

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <span>
#include <QBuffer>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QImageWriter>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QRawFont>
#include <QSvgGenerator>
#include <phon/gui/signal_figure.hpp>
#include <phon/gui/theme/figure_palette.hpp>
#include <phon/application/settings.hpp>
#include <phon/analysis/voice_quality.hpp>

namespace phonometrica {

namespace {

QString ftr(const char *text)
{
	return QCoreApplication::translate("SignalFigure", text);
}

QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

String toString(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

constexpr float NaN = std::numeric_limits<float>::quiet_NaN();

} // namespace


// ─────────────────────────────────────────────────
//  Spec
// ─────────────────────────────────────────────────

QStringList FigurePanel::axisTitles(FigurePanelKind kind, PitchScale scale)
{
	switch (kind)
	{
		case FigurePanelKind::Waveform:
			return {ftr("Amplitude"), ftr("Ampl.")};
		case FigurePanelKind::Spectrogram:
			return {ftr("Frequency (Hz)"), ftr("Freq. (Hz)"), QStringLiteral("Hz")};
		case FigurePanelKind::Pitch:
			if (scale == PitchScale::Semitones)
				return {ftr("Pitch (st re 100 Hz)"), ftr("Pitch (st)"), QStringLiteral("st")};
			return {ftr("Pitch (Hz)"), ftr("F0 (Hz)"), QStringLiteral("Hz")};
		case FigurePanelKind::Intensity:
			return {ftr("Intensity (dB)"), ftr("Int. (dB)"), QStringLiteral("dB")};
	}
	return {};
}

QString FigurePanel::name(int nchannel) const
{
	QString base;
	switch (kind)
	{
		case FigurePanelKind::Waveform: base = ftr("Waveform"); break;
		case FigurePanelKind::Spectrogram: base = ftr("Spectrogram"); break;
		case FigurePanelKind::Pitch: base = ftr("Pitch"); break;
		case FigurePanelKind::Intensity: base = ftr("Intensity"); break;
	}
	if (nchannel <= 1)
		return base;
	if (channel == 0)
		return ftr("%1 (average)").arg(base);
	return ftr("%1 (channel %2)").arg(base).arg(channel);
}

int SignalFigureSpec::visiblePanelCount() const
{
	return int(std::count_if(panels.begin(), panels.end(), [](auto &p) { return p.visible; }));
}

int SignalFigureSpec::visibleLayerCount() const
{
	return int(std::count_if(layers.begin(), layers.end(), [](auto &t) { return t.visible; }));
}

QString SignalFigureSpec::defaultFontFamily()
{
	// Bundled with the application (see Theme), and it covers the IPA.
	return QStringLiteral("Noto Sans");
}

static const char *FIGURE_CATEGORY = "figure";

void SignalFigureSpec::loadStyle()
{
	String cat(FIGURE_CATEGORY);
	auto number = [&](const char *key, double fallback) {
		try { return Settings::get_number(cat, key); } catch (...) { return fallback; }
	};
	auto boolean = [&](const char *key, bool fallback) {
		try { return Settings::get_boolean(cat, key); } catch (...) { return fallback; }
	};
	auto string = [&](const char *key) {
		try { return toQString(Settings::get_string(cat, key)); } catch (...) { return QString(); }
	};

	width_cm = std::clamp(number("width_cm", width_cm), 2.0, 100.0);
	height_cm = std::clamp(number("height_cm", height_cm), 2.0, 100.0);
	inches = boolean("inches", inches);
	font_family = string("font_family");
	font_size = std::clamp(number("font_size", font_size), 4.0, 36.0);
	dpi = std::clamp(int(number("dpi", dpi)), 72, 2400);
	colour = boolean("colour", colour);
	layer_height = std::clamp(number("layer_height", layer_height), 0.1, 2.0);
	layer_names = boolean("layer_names", layer_names);
	anchor_width = std::clamp(number("anchor_width", anchor_width), 0.1, 4.0);
	continuous_anchors = boolean("continuous_anchors", continuous_anchors);
	y_ends_only = boolean("y_ends_only", y_ends_only);
	time_ends_only = boolean("time_ends_only", time_ends_only);
	project_anchors = boolean("project_anchors", project_anchors);
	relative_time = boolean("relative_time", relative_time);

	auto style = string("anchor_style");
	if (style == QLatin1String("solid"))
		anchor_style = Qt::SolidLine;
	else if (style == QLatin1String("dot"))
		anchor_style = Qt::DotLine;
	else if (style == QLatin1String("dash"))
		anchor_style = Qt::DashLine;
}

void SignalFigureSpec::saveStyle() const
{
	String cat(FIGURE_CATEGORY);
	Settings::set_value(cat, "width_cm", width_cm);
	Settings::set_value(cat, "height_cm", height_cm);
	Settings::set_value(cat, "inches", inches);
	Settings::set_value(cat, "font_family", toString(font_family));
	Settings::set_value(cat, "font_size", font_size);
	Settings::set_value(cat, "dpi", double(dpi));
	Settings::set_value(cat, "colour", colour);
	Settings::set_value(cat, "layer_height", layer_height);
	Settings::set_value(cat, "layer_names", layer_names);
	Settings::set_value(cat, "anchor_width", anchor_width);
	Settings::set_value(cat, "continuous_anchors", continuous_anchors);
	Settings::set_value(cat, "y_ends_only", y_ends_only);
	Settings::set_value(cat, "time_ends_only", time_ends_only);
	Settings::set_value(cat, "project_anchors", project_anchors);
	Settings::set_value(cat, "relative_time", relative_time);
	const char *style = (anchor_style == Qt::SolidLine) ? "solid" : (anchor_style == Qt::DotLine) ? "dot" : "dash";
	Settings::set_value(cat, "anchor_style", String(style));
}

FigureAnalysisSettings FigureAnalysisSettings::fromSettings(const Sound &sound)
{
	FigureAnalysisSettings s;
	try { s.spectrogram = SpectrogramParams::from_settings(double(sound.sample_rate()) / 2); } catch (...) {}
	try { s.pitch = PitchParams::from_settings(); } catch (...) {}
	try { s.intensity = IntensityParams::from_settings(); } catch (...) {}
	try { s.formants = FormantTrackingParams::from_settings(); } catch (...) {}
	s.spectrogram.max_freq = (std::min)(s.spectrogram.max_freq, double(sound.sample_rate()) / 2);
	return s;
}


// ─────────────────────────────────────────────────
//  Data
// ─────────────────────────────────────────────────

namespace {

// Resolution of the computed data, from the size of the figure.
int waveformColumns(const SignalFigureSpec &spec)
{
	// 4 columns per point: finer than any printer, and the envelope stays a small polygon.
	return std::clamp(int(spec.widthPt() * 4), 200, 8000);
}

int spectrogramColumns(const SignalFigureSpec &spec)
{
	return std::clamp(int(spec.width_cm / 2.54 * spec.dpi), 100, 4000);
}

int spectrogramRows(const SignalFigureSpec &spec)
{
	// A spectrogram rarely takes more than about half of the figure's height.
	return std::clamp(int(spec.height_cm / 2.54 * spec.dpi * 0.6), 100, 1500);
}

double spectrogramTopFrequency(const FigurePanel &panel, const FigureAnalysisSettings &settings, double nyquist)
{
	if (!panel.auto_range && panel.y_max > panel.y_min && panel.y_max > 0)
		return (std::min)(panel.y_max, nyquist);
	return settings.spectrogram.max_freq;
}

void setAutoRange(FigurePanelData &d, const FigurePanel &panel, const FigureAnalysisSettings &settings, double nyquist)
{
	switch (panel.kind)
	{
		case FigurePanelKind::Waveform:
			d.auto_min = -1;
			d.auto_max = 1;
			break;
		case FigurePanelKind::Spectrogram:
			d.auto_min = 0;
			d.auto_max = spectrogramTopFrequency(panel, settings, nyquist);
			d.overlay_min = settings.pitch.min_pitch;
			d.overlay_max = settings.pitch.max_pitch;
			break;
		case FigurePanelKind::Pitch:
			d.auto_min = settings.pitch.min_pitch;
			d.auto_max = settings.pitch.max_pitch;
			break;
		case FigurePanelKind::Intensity:
			d.auto_min = settings.intensity.min_dB;
			d.auto_max = settings.intensity.max_dB;
			break;
	}
}

void computeWaveform(const Sound &sound, int channel, double t1, double t2, int columns, FigurePanelData &d)
{
	const double sr = sound.sample_rate();
	std::vector<std::span<const float>> chans;
	if (channel == 0)
	{
		for (int c = 1; c <= sound.nchannel(); c++)
			chans.push_back(sound.channel_view(c));
	}
	else
	{
		chans.push_back(sound.channel_view(channel));
	}
	if (chans.empty() || chans[0].empty())
		return;

	const intptr_t total = intptr_t(chans[0].size());
	const double inv = 1.0 / double(chans.size());
	auto sample = [&](intptr_t k) {
		double v = 0;
		for (auto &c : chans) v += c[size_t(k)];
		return float(v * inv);
	};

	// Sample k (0-based) is at time k / sr.
	const double pos1 = t1 * sr, pos2 = t2 * sr;
	const intptr_t k0 = std::clamp<intptr_t>(intptr_t(std::floor(pos1)), 0, total - 1);
	const intptr_t k1 = std::clamp<intptr_t>(intptr_t(std::ceil(pos2)), 0, total - 1);
	double peak = 0;

	if (k1 - k0 + 1 <= columns)
	{
		d.samples.first_time = double(k0) / sr;
		d.samples.step = 1.0 / sr;
		d.samples.values.reserve(size_t(k1 - k0 + 1));
		for (intptr_t k = k0; k <= k1; k++)
		{
			float v = sample(k);
			d.samples.values.push_back(v);
			if (k >= pos1 && k <= pos2) peak = (std::max)(peak, double(std::abs(v)));
		}
	}
	else
	{
		d.lo.resize(size_t(columns));
		d.hi.resize(size_t(columns));
		const double per_col = (pos2 - pos1) / columns;
		for (int i = 0; i < columns; i++)
		{
			// Each column reaches the first sample of the next one, so that the envelope has no gaps.
			intptr_t a = std::clamp<intptr_t>(intptr_t(std::floor(pos1 + i * per_col)), 0, total - 1);
			intptr_t b = std::clamp<intptr_t>(intptr_t(std::ceil(pos1 + (i + 1) * per_col)), 0, total - 1);
			float lo = std::numeric_limits<float>::max(), hi = std::numeric_limits<float>::lowest();
			for (intptr_t k = a; k <= b; k++)
			{
				float v = sample(k);
				lo = (std::min)(lo, v);
				hi = (std::max)(hi, v);
			}
			d.lo[size_t(i)] = lo;
			d.hi[size_t(i)] = hi;
			peak = (std::max)(peak, (std::max)(double(std::abs(lo)), double(std::abs(hi))));
		}
	}

	if (peak <= 0) peak = 1;
	d.auto_min = -peak;
	d.auto_max = peak;
}

void computePitch(const Sound &sound, int channel, double t1, double t2, const PitchParams &params,
                  FigurePanelData &d)
{
	if (!(params.time_step > 0) || !(params.min_pitch > 0))
		throw std::runtime_error(ftr("invalid pitch settings").toStdString());
	if ((t2 - t1) / params.time_step > 2e6)
		throw std::runtime_error(ftr("the time range is too long for pitch tracking").toStdString());

	// Track a little beyond the range, so that the contour does not suffer from edge effects inside it.
	const double pad = (std::max)(3.0 / params.min_pitch, 2 * params.time_step);
	const double from = (std::max)(0.0, t1 - pad);
	const double to = (std::min)(sound.duration(), t2 + pad);
	const intptr_t first = sound.time_to_frame(from);
	const intptr_t last = sound.time_to_frame(to);
	if (last - first < 16)
		throw std::runtime_error(ftr("the time range is too short for pitch tracking").toStdString());

	auto values = compute_pitch(sound, channel, first, last, params);
	// Value k lies at the centre of the tracker's frame k (see speech::get_pitch_frame_timing).
	auto timing = speech::get_pitch_frame_timing(params.algorithm, sound.sample_rate(), params.min_pitch,
	                                             params.time_step, params.use_gaussian);
	d.track.first_time = sound.frame_to_time(first) + timing.first_offset;
	d.track.step = timing.step;
	d.track.values.reserve(values.size());
	for (double f : values)
		d.track.values.push_back((std::isfinite(f) && f > 0) ? float(f) : NaN);
}

void computeIntensity(Sound &sound, int channel, double t1, double t2, const IntensityParams &params,
                      FigurePanelData &d)
{
	const double step = params.effective_time_step();
	if (!(step > 0))
		throw std::runtime_error(ftr("invalid intensity settings").toStdString());
	if ((t2 - t1) / step > 5e6)
		throw std::runtime_error(ftr("the time range is too long for intensity").toStdString());

	auto contour = sound.get_intensity_contour(channel, t1, t2, params.min_pitch, step);
	d.track.first_time = contour.first_time;
	d.track.step = contour.time_step;
	d.track.values.reserve(contour.values.size());
	for (double v : contour.values)
		d.track.values.push_back(std::isfinite(v) ? float(v) : NaN);
}

void computeFormants(Sound &sound, int channel, double t1, double t2, const FormantTrackingParams &params,
                     FigurePanelData &d)
{
	const double step = params.time_step;
	if (!(step > 0) || params.nformant <= 0)
		return;
	// Frames on a grid anchored at 0, as in the views.
	const intptr_t k0 = intptr_t(std::ceil(t1 / step));
	const intptr_t k1 = intptr_t(std::floor(t2 / step));
	if (k1 < k0 || k1 - k0 > 100000)
		return;

	std::vector<double> times;
	times.reserve(size_t(k1 - k0 + 1));
	for (intptr_t k = k0; k <= k1; k++)
		times.push_back(double(k) * step);

	auto frames = sound.get_formant_frames(channel, times, params.max_freq, params.window_length, params.lpc_order);
	d.formant_tracks.assign(size_t(params.nformant), FigureTrack());
	for (auto &track : d.formant_tracks)
	{
		track.first_time = double(k0) * step;
		track.step = step;
		track.values.assign(times.size(), NaN);
	}
	for (size_t i = 0; i < frames.size() && i < times.size(); i++)
	{
		for (size_t j = 0; j < frames[i].size() && j < d.formant_tracks.size(); j++)
		{
			double f = frames[i][j].first;
			if (std::isfinite(f))
				d.formant_tracks[j].values[i] = float(f);
		}
	}
}

void computePulses(const Sound &sound, int channel, double t1, double t2, const PitchParams &pitch, FigurePanelData &d)
{
	// Beyond this, pulses blur into a solid band anyway (and REAPER takes seconds).
	if (t2 - t1 > 60)
		return;
	const double sr = sound.sample_rate();
	const double from = (std::max)(0.0, t1 - 0.05);
	const double to = (std::min)(sound.duration(), t2 + 0.05);
	const intptr_t first = sound.time_to_frame(from), last = sound.time_to_frame(to);
	if (last - first < 16)
		return;
	auto samples = sound.get_channel(channel, first, last);
	std::vector<double> mono(samples.begin(), samples.end());
	auto pulses = speech::compute_glottal_pulses(std::span<const double>(mono.data(), mono.size()), sr,
	                                             pitch.min_pitch, (std::max)(pitch.max_pitch, pitch.min_pitch + 1));
	const double offset = double(first - 1) / sr;
	for (double t : pulses)
	{
		t += offset;
		if (t >= t1 && t <= t2)
			d.pulses.push_back(t);
	}
}

} // namespace

std::vector<FigurePanelData> pendingFigurePanels(const SignalFigureSpec &spec, const FigureAnalysisSettings &settings,
                                                 double nyquist)
{
	std::vector<FigurePanelData> result;
	for (auto &panel : spec.panels)
	{
		if (!panel.visible)
			continue;
		FigurePanelData d;
		d.kind = panel.kind;
		d.channel = panel.channel;
		setAutoRange(d, panel, settings, nyquist);
		result.push_back(std::move(d));
	}
	return result;
}

std::vector<FigurePanelData> computeFigurePanels(Sound &sound, const SignalFigureSpec &spec,
                                                 const FigureAnalysisSettings &settings)
{
	const double nyquist = double(sound.sample_rate()) / 2;
	auto result = pendingFigurePanels(spec, settings, nyquist);
	const double t1 = (std::max)(0.0, spec.t1);
	const double t2 = (std::min)(sound.duration(), spec.t2);
	SpectrogramKernel kernel; // shared by the spectrogram panels: they have the same window

	size_t i = 0;
	for (auto &panel : spec.panels)
	{
		if (!panel.visible)
			continue;
		auto &d = result[i++];

		try
		{
			if (!(t2 > t1))
				throw std::runtime_error(ftr("empty time range").toStdString());

			switch (panel.kind)
			{
				case FigurePanelKind::Waveform:
					computeWaveform(sound, panel.channel, t1, t2, waveformColumns(spec), d);
					if (panel.pulses)
					{
						try { computePulses(sound, panel.channel, t1, t2, settings.pitch, d); }
						catch (...) {} // no pulses rather than no waveform
					}
					break;
				case FigurePanelKind::Spectrogram:
				{
					auto params = settings.spectrogram;
					params.max_freq = spectrogramTopFrequency(panel, settings, nyquist);
					d.raster = kernel.compute(sound, panel.channel, params, spectrogramColumns(spec),
					                          spectrogramRows(spec), t1, t2 - t1, d.raster_min_dB, d.raster_max_dB);
					d.dynamic_range = params.dynamic_range;
					d.max_freq = params.max_freq;
					// The overlays fail on their own: the spectrogram is still worth showing.
					if (panel.formants)
					{
						try { computeFormants(sound, panel.channel, t1, t2, settings.formants, d); }
						catch (...) {}
					}
					if (panel.pitch_overlay)
					{
						try { computePitch(sound, panel.channel, t1, t2, settings.pitch, d); }
						catch (...) {}
					}
					break;
				}
				case FigurePanelKind::Pitch:
					computePitch(sound, panel.channel, t1, t2, settings.pitch, d);
					break;
				case FigurePanelKind::Intensity:
					computeIntensity(sound, panel.channel, t1, t2, settings.intensity, d);
					break;
			}
		}
		catch (std::exception &e)
		{
			d.error = QString::fromUtf8(e.what());
		}
		catch (...)
		{
			d.error = ftr("analysis failed");
		}
		d.ready = true;
	}

	return result;
}

std::vector<FigureLayerData> extractFigureLayers(const Annotation &annot, const SignalFigureSpec &spec)
{
	std::vector<FigureLayerData> result;
	for (auto &layer : spec.layers)
	{
		if (!layer.visible)
			continue;
		FigureLayerData td;
		if (layer.index >= 0 && layer.index < annot.layer_count())
		{
			td.name = toQString(annot.get_layer_label(layer.index));
			td.instants = annot.layer_has_instants(layer.index);
			for (auto &ev : annot.get_slice(layer.index, spec.t1, spec.t2))
			{
				if (ev.end < spec.t1 || ev.start > spec.t2)
					continue;
				td.items.push_back({ev.start, ev.end, toQString(ev.text)});
			}
		}
		result.push_back(std::move(td));
	}
	return result;
}

bool sameFigureData(const SignalFigureSpec &a, const SignalFigureSpec &b, bool resolution)
{
	if (a.t1 != b.t1 || a.t2 != b.t2)
		return false;
	if (resolution && (a.width_cm != b.width_cm || a.height_cm != b.height_cm || a.dpi != b.dpi))
		return false;

	auto visible = [](const SignalFigureSpec &s) {
		std::vector<const FigurePanel *> v;
		for (auto &p : s.panels)
			if (p.visible) v.push_back(&p);
		return v;
	};
	auto va = visible(a), vb = visible(b);
	if (va.size() != vb.size())
		return false;
	for (size_t i = 0; i < va.size(); i++)
	{
		auto &pa = *va[i], &pb = *vb[i];
		if (!pa.sameContent(pb) || pa.formants != pb.formants || pa.pitch_overlay != pb.pitch_overlay
		    || pa.pulses != pb.pulses)
			return false;
		// The top frequency of a spectrogram is part of its computation.
		if (pa.kind == FigurePanelKind::Spectrogram
		    && (pa.auto_range != pb.auto_range || (!pa.auto_range && (pa.y_min != pb.y_min || pa.y_max != pb.y_max))))
			return false;
	}
	return true;
}


// ─────────────────────────────────────────────────
//  Rendering
// ─────────────────────────────────────────────────

namespace {

// A font of `size_pt` points in the painter's coordinates, which are points: Qt converts point sizes with the
// device's resolution, which the painter's scaling (device resolution / 72) then applies a second time.
QFont figureFont(const QPainter &p, const QString &family, double size_pt, bool bold = false)
{
	QFont f(family);
	const double dpi = (p.device() && p.device()->logicalDpiY() > 0) ? p.device()->logicalDpiY() : 72;
	f.setPointSizeF(size_pt * 72.0 / dpi);
	f.setHintingPreference(QFont::PreferNoHinting);
	f.setStyleStrategy(QFont::PreferAntialias);
	if (bold) f.setWeight(QFont::DemiBold);
	return f;
}

// Numbers with a true minus sign, and without "-0".
QString formatNumber(double v, int decimals)
{
	if (std::abs(v) < 0.5 * std::pow(10.0, -decimals))
		v = 0;
	QString s = QString::number(v, 'f', decimals);
	if (s.startsWith(QLatin1Char('-')))
		s.replace(0, 1, QChar(0x2212));
	return s;
}

// 1, 2, 2.5 or 5 times a power of 10, at least `raw` (2.5 only when `quarters` is true).
double niceStep(double raw, bool quarters = true)
{
	if (!(raw > 0)) return 1;
	double mag = std::pow(10.0, std::floor(std::log10(raw)));
	for (double m : {1.0, 2.0, 2.5, 5.0, 10.0})
	{
		if (m == 2.5 && !quarters)
			continue;
		if (m * mag >= raw * (1 - 1e-9))
			return m * mag;
	}
	return 10 * mag;
}

int decimalsFor(double step)
{
	// As many decimals as the step needs to be exact (0.25 needs 2).
	int d = 0;
	double scaled = step;
	while (d < 10 && std::abs(scaled - std::round(scaled)) > 1e-6 * (std::max)(1.0, std::abs(scaled)))
	{
		scaled *= 10;
		d++;
	}
	return d;
}

struct Tick
{
	double value;  // in axis units
	QString text;
};

std::vector<Tick> ticksWithStep(double lo, double hi, double step, double shift = 0)
{
	std::vector<Tick> ticks;
	const int decimals = decimalsFor(step);
	double first = std::ceil(lo / step - 1e-9) * step;
	for (int i = 0; i < 1000; i++)
	{
		double v = first + i * step;
		if (v > hi + step * 1e-9)
			break;
		if (std::abs(v) < step * 1e-9)
			v = 0;
		ticks.push_back({v + shift, formatNumber(v, decimals)});
	}
	return ticks;
}

// Ticks on [lo, hi] at least `min_spacing` apart on an axis `length` long.
std::vector<Tick> niceTicks(double lo, double hi, double length, double min_spacing)
{
	if (!(hi > lo) || !(length > 0))
		return {};
	int target = (std::max)(1, int(length / min_spacing));
	return ticksWithStep(lo, hi, niceStep((hi - lo) / target));
}

// Only the ends of the axis (and zero when it is inside), with as many decimals as three significant digits need.
// A number with at most `max_decimals` decimals, without trailing zeros: 0.7, 165.72.
QString plainNumber(double v, int max_decimals)
{
	QString s = formatNumber(v, max_decimals);
	if (s.contains(QLatin1Char('.')))
	{
		while (s.endsWith(QLatin1Char('0'))) s.chop(1);
		if (s.endsWith(QLatin1Char('.'))) s.chop(1);
	}
	return s;
}

// Only the ends of the axis (and zero when it is inside), with at most three significant digits: 0.7, 0.414, 5000.
std::vector<Tick> minMaxTicks(double lo, double hi, bool with_zero)
{
	auto format = [](double v) {
		double a = std::abs(v);
		int decimals = (a > 0 && std::abs(v - std::round(v)) > 1e-9)
			? std::clamp(2 - int(std::floor(std::log10(a))), 0, 6) : 0;
		return plainNumber(v, decimals);
	};
	std::vector<Tick> ticks{{lo, format(lo)}};
	if (with_zero && lo < 0 && hi > 0)
		ticks.push_back({0, QStringLiteral("0")});
	ticks.push_back({hi, format(hi)});
	return ticks;
}

QPen anchorPen(const SignalFigureSpec &spec, const QColor &colour)
{
	const double w = spec.anchor_width;
	QPen pen(colour, w);
	pen.setCapStyle(Qt::FlatCap);
	// Qt's patterns are in pen widths, which makes them vanish with thin pens: set them in points instead.
	if (spec.anchor_style == Qt::DashLine)
		pen.setDashPattern({3.0 / w, 2.0 / w});
	else if (spec.anchor_style == Qt::DotLine)
		pen.setDashPattern({1.0, 1.6 / w});
	return pen;
}

// Times at which a layer has an anchor, inside (t1, t2).
std::vector<double> layerAnchors(const FigureLayerData &layer, double t1, double t2)
{
	std::set<double> times;
	for (auto &item : layer.items)
	{
		if (item.start > t1 && item.start < t2) times.insert(item.start);
		if (item.end > t1 && item.end < t2) times.insert(item.end);
	}
	return {times.begin(), times.end()};
}

// A value axis of a panel: maps values (Hz for pitch, whatever the scale) to y, linearly, logarithmically or in
// semitones re 100 Hz.
struct ValueAxis
{
	PitchScale scale = PitchScale::Linear;
	double lo = 0, hi = 1;
	double top = 0, bottom = 1;

	double transform(double v) const
	{
		switch (scale)
		{
			case PitchScale::Log: return (v > 0) ? std::log(v) : std::numeric_limits<double>::quiet_NaN();
			case PitchScale::Semitones: return (v > 0) ? 12 * std::log2(v / 100) : std::numeric_limits<double>::quiet_NaN();
			default: return v;
		}
	}

	double y(double v) const
	{
		const double a = transform(lo), b = transform(hi);
		return bottom - (transform(v) - a) / (b - a) * (bottom - top);
	}

	// A range the scale can show: positive for the logarithmic scales, increasing.
	void sanitize()
	{
		if (scale != PitchScale::Linear)
		{
			lo = (std::max)(lo, 1.0);
			hi = (std::max)(hi, lo * 1.01);
		}
		if (!(hi > lo))
		{
			lo = 0;
			hi = 1;
		}
	}
};

// Ticks of a value axis: the ends only, or regular ticks at least `spacing` apart (falling back to the ends when there
// is no room for two).
std::vector<Tick> axisTicks(const ValueAxis &axis, double spacing, bool ends_only, bool with_zero)
{
	const double length = axis.bottom - axis.top;
	std::vector<Tick> ticks;

	if (axis.scale == PitchScale::Semitones)
	{
		// Ticks in semitones, placed at the frequency they stand for.
		const double s0 = axis.transform(axis.lo), s1 = axis.transform(axis.hi);
		auto st = ends_only ? minMaxTicks(s0, s1, false) : niceTicks(s0, s1, length, spacing);
		if (st.size() < 2)
			st = minMaxTicks(s0, s1, false);
		for (auto &t : st)
			ticks.push_back({100 * std::exp2(t.value / 12), t.text});
		return ticks;
	}

	if (axis.scale == PitchScale::Log && !ends_only)
	{
		// The densest of these mantissa sets whose ticks are far enough apart.
		const std::vector<std::vector<double>> sets{{1, 1.5, 2, 3, 5, 7}, {1, 2, 5}, {1}};
		for (auto &set : sets)
		{
			std::vector<Tick> candidate;
			for (int e = int(std::floor(std::log10(axis.lo))); e <= int(std::ceil(std::log10(axis.hi))); e++)
			{
				for (double m : set)
				{
					double v = m * std::pow(10.0, e);
					if (v >= axis.lo * (1 - 1e-9) && v <= axis.hi * (1 + 1e-9))
						candidate.push_back({v, plainNumber(v, (std::max)(0, -e + 1))});
				}
			}
			bool spaced = candidate.size() >= 2;
			for (size_t i = 1; i < candidate.size() && spaced; i++)
				spaced = axis.y(candidate[i - 1].value) - axis.y(candidate[i].value) >= spacing;
			if (spaced)
				return candidate;
		}
		return minMaxTicks(axis.lo, axis.hi, false);
	}

	if (!ends_only)
		ticks = niceTicks(axis.lo, axis.hi, length, spacing);
	if (ends_only || ticks.size() < 2)
		ticks = minMaxTicks(axis.lo, axis.hi, with_zero && length > 3 * spacing / 1.6);
	return ticks;
}

// A sampled contour as a line broken where there are no values (or as one dot per frame).
void drawTrack(QPainter &p, const FigureTrack &track, double t1, double t2, const std::function<QPointF(double, double)> &map,
               const QPen &pen, bool dots = false)
{
	if (track.values.empty() || !(track.step > 0))
		return;

	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	const intptr_t n = intptr_t(track.values.size());
	const intptr_t k0 = std::clamp<intptr_t>(intptr_t(std::floor((t1 - track.first_time) / track.step)) - 1, 0, n - 1);
	const intptr_t k1 = std::clamp<intptr_t>(intptr_t(std::ceil((t2 - track.first_time) / track.step)) + 1, 0, n - 1);
	const double dot_radius = (std::max)(0.6, pen.widthF() * 0.75);

	QPolygonF run;
	auto flush = [&]() {
		if (dots || run.size() == 1)
		{
			// A frame on its own (or every frame in dot style): a dot as wide as the line.
			p.save();
			p.setPen(Qt::NoPen);
			p.setBrush(pen.color());
			for (auto &pt : run)
				p.drawEllipse(pt, dot_radius, dot_radius);
			p.restore();
		}
		else if (run.size() > 1)
		{
			p.drawPolyline(run);
		}
		run.clear();
	};

	for (intptr_t k = k0; k <= k1; k++)
	{
		float v = track.values[size_t(k)];
		QPointF pt = std::isnan(v) ? QPointF() : map(track.first_time + double(k) * track.step, v);
		if (std::isnan(v) || !std::isfinite(pt.y()))
		{
			flush();
			continue;
		}
		run.append(pt);
	}
	flush();
}

// A track over a spectrogram: a white halo under it keeps it visible on dark areas.
void drawTrackWithHalo(QPainter &p, const FigureTrack &track, double t1, double t2,
                       const std::function<QPointF(double, double)> &map, const QPen &pen, const QColor &halo,
                       bool dots)
{
	QPen under = pen;
	under.setColor(halo);
	under.setWidthF(pen.widthF() + 1.4);
	drawTrack(p, track, t1, t2, map, under, dots);
	drawTrack(p, track, t1, t2, map, pen, dots);
}

} // namespace

void renderSignalFigure(QPainter &p, const SignalFigureSpec &spec, const SignalFigureData &data)
{
	const auto &pal = figurePalette(spec.colour);
	const double W = spec.widthPt(), H = spec.heightPt();
	const double fs = spec.font_size;
	const double t1 = spec.t1, t2 = spec.t2;

	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::TextAntialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.fillRect(QRectF(0, 0, W, H), pal.background);

	const QString family = spec.fontFamily();
	const QFont label_font = figureFont(p, family, fs);
	const QFont tick_font = figureFont(p, family, fs * 0.9);
	const QFont title_font = figureFont(p, family, fs * 1.2, true);
	const QFontMetricsF lfm(label_font, p.device());
	const QFontMetricsF tfm(tick_font, p.device());
	const QFontMetricsF hfm(title_font, p.device());

	const double pad = 0.4 * fs;
	const double tick_len = 0.35 * fs;
	const double tick_gap = 0.25 * fs;
	const double frame_width = 0.6;
	const QPen ink_pen(pal.ink, frame_width, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);

	// ── What to draw ──

	struct PanelSlot
	{
		const FigurePanel *spec = nullptr;
		const FigurePanelData *data = nullptr; // null while it is computed
		QRectF rect;
		ValueAxis axis;
		std::vector<Tick> ticks;
		QString title;
		// The pitch overlay of a spectrogram and its axis, on the right.
		bool overlay = false;
		ValueAxis overlay_axis;
		std::vector<Tick> overlay_ticks;
		QString overlay_title;
		double y(double v) const { return axis.y(v); }
	};
	struct LayerSlot
	{
		const FigureLayer *spec;
		const FigureLayerData *data;
		QRectF rect;
	};

	std::vector<PanelSlot> panels;
	std::set<int> channels;
	{
		size_t i = 0;
		for (auto &panel : spec.panels)
		{
			if (!panel.visible) continue;
			const FigurePanelData *d = nullptr;
			if (i < data.panels.size() && data.panels[i].kind == panel.kind && data.panels[i].channel == panel.channel)
				d = &data.panels[i];
			i++;
			PanelSlot slot;
			slot.spec = &panel;
			slot.data = d;
			panels.push_back(std::move(slot));
			channels.insert(panel.channel);
		}
	}
	std::vector<LayerSlot> layers;
	{
		size_t i = 0;
		for (auto &layer : spec.layers)
		{
			if (!layer.visible) continue;
			if (i < data.layers.size())
				layers.push_back({&layer, &data.layers[i], QRectF()});
			i++;
		}
	}

	if ((panels.empty() && layers.empty()) || !(t2 > t1))
	{
		p.setFont(label_font);
		p.setPen(pal.message);
		p.drawText(QRectF(0, 0, W, H), Qt::AlignCenter, ftr("Nothing to show"));
		p.restore();
		return;
	}

	// ── Vertical layout ──

	double top = pad + tfm.height() / 2;
	if (!spec.title.isEmpty())
		top += hfm.height() + 0.4 * fs;
	const double bottom = pad + tick_len + tick_gap + tfm.height() + 0.3 * fs + lfm.height();
	const double gap_signal = tfm.height();
	const double gap_layers = (!panels.empty() && !layers.empty()) ? 0.5 * tfm.height() : 0;
	const int ns = int(panels.size()), nt = int(layers.size());

	double avail = H - top - bottom - (std::max)(0, ns - 1) * gap_signal - gap_layers;
	avail = (std::max)(avail, 1.0);
	double sum_weights = 0;
	for (auto &slot : panels) sum_weights += (std::max)(0.05, slot.spec->weight);

	// Layers want room for a line of text, and their share of the height (layer_height, relative to a signal panel of
	// weight 1); but the signal panels keep at least half of the height whatever the number of layers. When layers get
	// less than a comfortable line, their labels are set in a smaller font.
	const double layer_comfort = 1.35 * lfm.height();
	double layer_h = 0;
	if (nt > 0)
	{
		if (ns == 0)
		{
			layer_h = avail / nt;
		}
		else
		{
			double unit = avail / (sum_weights + nt * spec.layer_height);
			layer_h = (std::max)(unit * spec.layer_height, layer_comfort);
			layer_h = (std::min)(layer_h, 0.5 * avail / nt);
		}
	}
	const double layer_fs = (layer_h > 0 && layer_h < layer_comfort) ? (std::max)(5.0, fs * layer_h / layer_comfort) : fs;
	const QFont layer_font = figureFont(p, family, layer_fs);
	const QFontMetricsF nfm(layer_font, p.device());
	const double signal_avail = (std::max)(0.0, avail - nt * layer_h);

	{
		double y = top;
		for (auto &slot : panels)
		{
			double h = signal_avail * (std::max)(0.05, slot.spec->weight) / sum_weights;
			slot.rect = QRectF(0, y, 0, h);
			y += h + gap_signal;
		}
		if (ns > 0) y += gap_layers - gap_signal;
		for (auto &slot : layers)
		{
			slot.rect = QRectF(0, y, 0, layer_h);
			y += layer_h;
		}
	}

	// ── Y ranges, ticks and titles ──

	for (auto &slot : panels)
	{
		auto &ps = *slot.spec;
		auto &axis = slot.axis;
		axis.scale = (ps.kind == FigurePanelKind::Pitch) ? ps.pitch_scale : PitchScale::Linear;
		axis.top = slot.rect.top();
		axis.bottom = slot.rect.bottom();
		if (!ps.auto_range && ps.y_max > ps.y_min)
		{
			axis.lo = ps.y_min;
			axis.hi = ps.y_max;
		}
		else if (slot.data)
		{
			axis.lo = slot.data->auto_min;
			axis.hi = slot.data->auto_max;
		}
		axis.sanitize();

		const double spacing = 1.6 * tfm.height();
		slot.ticks = axisTicks(axis, spacing, spec.y_ends_only, ps.kind == FigurePanelKind::Waveform);

		// The longest title that fits along the panel; no title rather than a truncated one.
		const QString suffix = (channels.size() > 1)
			? ((ps.channel == 0) ? ftr(", average") : ftr(", ch. %1").arg(ps.channel)) : QString();
		auto fitting = [&](const QStringList &titles) {
			for (auto &title : titles)
				if (lfm.horizontalAdvance(title + suffix) <= slot.rect.height())
					return title + suffix;
			return QString();
		};
		slot.title = fitting(FigurePanel::axisTitles(ps.kind, axis.scale));

		if (ps.kind == FigurePanelKind::Spectrogram && ps.pitch_overlay)
		{
			slot.overlay = true;
			auto &oa = slot.overlay_axis;
			oa.scale = ps.pitch_scale;
			oa.top = axis.top;
			oa.bottom = axis.bottom;
			if (slot.data)
			{
				oa.lo = slot.data->overlay_min;
				oa.hi = slot.data->overlay_max;
			}
			oa.sanitize();
			slot.overlay_ticks = axisTicks(oa, spacing, spec.y_ends_only, false);
			slot.overlay_title = fitting(FigurePanel::axisTitles(FigurePanelKind::Pitch, oa.scale));
		}
	}

	// A true minus sign when the font has one, else an en dash (same width as a digit in most fonts), so that a figure
	// does not pull in a fallback font for one glyph.
	// (QFontMetrics::inFont() also counts fallback fonts: ask the font itself.)
	const QRawFont raw_font = QRawFont::fromFont(tick_font);
	const QChar minus = raw_font.supportsCharacter(QChar(0x2212)) ? QChar(0x2212)
	                  : raw_font.supportsCharacter(QChar(0x2013)) ? QChar(0x2013) : QChar('-');
	auto fixMinus = [minus](std::vector<Tick> &ticks) {
		if (minus == QChar(0x2212)) return;
		for (auto &tick : ticks) tick.text.replace(QChar(0x2212), minus);
	};
	for (auto &slot : panels)
	{
		fixMinus(slot.ticks);
		fixMinus(slot.overlay_ticks);
	}

	// ── Horizontal layout ──

	double max_tick_w = 0;
	for (auto &slot : panels)
		for (auto &tick : slot.ticks)
			max_tick_w = (std::max)(max_tick_w, tfm.horizontalAdvance(tick.text));

	double left = pad;
	if (ns > 0)
		left += lfm.height() + 0.35 * fs + max_tick_w + tick_gap + tick_len;
	if (spec.layer_names && nt > 0)
	{
		double name_w = 0;
		for (auto &slot : layers)
			name_w = (std::max)(name_w, nfm.horizontalAdvance(slot.data->name));
		left = (std::max)(left, pad + (std::min)(name_w, 0.25 * W) + 0.5 * fs);
	}

	const double d0 = spec.relative_time ? 0 : t1;
	const double d1 = spec.relative_time ? t2 - t1 : t2;
	double right = pad + tfm.horizontalAdvance(formatNumber(d1, 3)) / 2;
	// Room for the axis of a pitch overlay.
	double max_overlay_tick_w = 0;
	bool any_overlay = false;
	for (auto &slot : panels)
	{
		if (!slot.overlay) continue;
		any_overlay = true;
		for (auto &tick : slot.overlay_ticks)
			max_overlay_tick_w = (std::max)(max_overlay_tick_w, tfm.horizontalAdvance(tick.text));
	}
	if (any_overlay)
		right = (std::max)(right, pad + lfm.height() + 0.35 * fs + max_overlay_tick_w + tick_gap + tick_len);
	const double plot_left = left;
	const double plot_w = (std::max)(1.0, W - left - right);
	auto timeToX = [&](double t) { return plot_left + (t - t1) / (t2 - t1) * plot_w; };

	for (auto &slot : panels)
		slot.rect = QRectF(plot_left, slot.rect.top(), plot_w, slot.rect.height());
	for (auto &slot : layers)
		slot.rect = QRectF(plot_left, slot.rect.top(), plot_w, slot.rect.height());

	// Time ticks: the start and end of the range (to the millisecond), or the finest nice step whose labels do not
	// run into each other.
	std::vector<Tick> time_ticks;
	if (spec.time_ends_only)
	{
		time_ticks = {{t1, plainNumber(d0, 3)}, {t2, plainNumber(d1, 3)}};
		fixMinus(time_ticks);
	}
	else
	{
		double step = niceStep((d1 - d0) / (std::max)(1.0, plot_w / (4 * fs)), false);
		for (int iter = 0; iter < 12; iter++)
		{
			time_ticks = ticksWithStep(d0, d1, step, t1 - d0);
			fixMinus(time_ticks);
			double widest = 0;
			for (auto &tick : time_ticks)
				widest = (std::max)(widest, tfm.horizontalAdvance(tick.text));
			if (widest + fs <= step / (d1 - d0) * plot_w)
				break;
			step = niceStep(step * 1.01, false);
		}
	}

	// ── Title ──

	if (!spec.title.isEmpty())
	{
		p.setFont(title_font);
		p.setPen(pal.ink);
		p.drawText(QRectF(0, pad, W, hfm.height()), Qt::AlignHCenter | Qt::AlignTop,
		           hfm.elidedText(spec.title, Qt::ElideRight, W - 2 * pad));
	}

	// ── Signal panels: content ──

	for (auto &slot : panels)
	{
		const QRectF r = slot.rect;
		const auto *d = slot.data;
		p.save();
		p.setClipRect(r);

		auto message = [&](const QString &text) {
			p.setFont(tick_font);
			p.setPen(pal.message);
			p.drawText(r, Qt::AlignCenter, tfm.elidedText(text, Qt::ElideRight, r.width() - fs));
		};

		if (!d || !d->ready)
		{
			message(ftr("Computing..."));
		}
		else if (!d->error.isEmpty())
		{
			message(d->error);
		}
		else
		{
			auto map = [&](double t, double v) { return QPointF(timeToX(t), slot.y(v)); };

			switch (slot.spec->kind)
			{
				case FigurePanelKind::Waveform:
				{
					if (slot.axis.lo < 0 && slot.axis.hi > 0)
					{
						p.setPen(QPen(pal.zero_line, 0.4));
						p.drawLine(QPointF(r.left(), slot.y(0)), QPointF(r.right(), slot.y(0)));
					}
					if (!d->samples.values.empty())
					{
						QPolygonF line;
						line.reserve(qsizetype(d->samples.values.size()));
						for (size_t k = 0; k < d->samples.values.size(); k++)
							line.append(map(d->samples.first_time + double(k) * d->samples.step, d->samples.values[k]));
						QPen pen(pal.wave, 0.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
						p.setPen(pen);
						p.drawPolyline(line);
						// Few enough samples to tell apart: mark them.
						if (line.size() > 1 && line[1].x() - line[0].x() > 4)
						{
							p.setPen(Qt::NoPen);
							p.setBrush(pal.wave);
							for (auto &pt : line)
								p.drawEllipse(pt, 0.9, 0.9);
						}
					}
					else if (!d->lo.empty())
					{
						// The envelope as one polygon: the maxima left to right, then the minima back.
						const size_t n = d->lo.size();
						const double col_w = r.width() / double(n);
						QPolygonF poly;
						poly.reserve(qsizetype(2 * n));
						for (size_t i = 0; i < n; i++)
							poly.append(QPointF(r.left() + (double(i) + 0.5) * col_w, slot.y(d->hi[i])));
						for (size_t i = n; i-- > 0;)
							poly.append(QPointF(r.left() + (double(i) + 0.5) * col_w, slot.y(d->lo[i])));
						// The outline gives the trace a minimum thickness where the signal is flat.
						p.setPen(QPen(pal.wave, 0.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
						p.setBrush(pal.wave);
						p.drawPolygon(poly);
					}
					if (!d->pulses.empty())
					{
						p.setPen(QPen(pal.pulse, 0.35, Qt::SolidLine, Qt::FlatCap));
						for (double t : d->pulses)
							p.drawLine(QPointF(timeToX(t), r.top()), QPointF(timeToX(t), r.bottom()));
					}
					break;
				}
				case FigurePanelKind::Spectrogram:
				{
					if (d->raster.rows() > 0 && d->raster.cols() > 0 && d->max_freq > 0)
					{
						if (d->image.isNull() || d->image_colormap != int(pal.spectrogram))
						{
							d->image = spectrogramImage(d->raster, d->raster_min_dB, d->raster_max_dB,
							                            d->dynamic_range, colormapTable(pal.spectrogram));
							d->image_colormap = int(pal.spectrogram);
						}
						QRectF target(r.left(), slot.y(d->max_freq), r.width(), slot.y(0) - slot.y(d->max_freq));
						p.drawImage(target, d->image, QRectF(d->image.rect()));
					}
					// Formants as dots, with a halo so that they show on dark areas too.
					for (auto &track : d->formant_tracks)
					{
						if (!(track.step > 0)) continue;
						p.setPen(Qt::NoPen);
						for (int pass = 0; pass < 2; pass++)
						{
							p.setBrush(pass == 0 ? pal.halo : pal.formant);
							const double radius = (pass == 0) ? 1.35 : 0.85;
							for (size_t k = 0; k < track.values.size(); k++)
							{
								float f = track.values[k];
								double t = track.first_time + double(k) * track.step;
								if (std::isnan(f) || f > d->max_freq || t < t1 || t > t2) continue;
								p.drawEllipse(QPointF(timeToX(t), slot.y(f)), radius, radius);
							}
						}
					}
					if (slot.overlay)
					{
						auto overlay_map = [&](double t, double v) {
							return QPointF(timeToX(t), slot.overlay_axis.y(v));
						};
						drawTrackWithHalo(p, d->track, t1, t2, overlay_map,
						                  QPen(pal.pitch, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin), pal.halo,
						                  slot.spec->pitch_dots);
					}
					break;
				}
				case FigurePanelKind::Pitch:
					drawTrack(p, d->track, t1, t2, map, QPen(pal.pitch, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin),
					          slot.spec->pitch_dots);
					break;
				case FigurePanelKind::Intensity:
					drawTrack(p, d->track, t1, t2, map,
					          QPen(pal.intensity, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
					break;
			}
		}
		p.restore();
	}

	// ── Anchors projected from the layers ──

	if (!panels.empty() && spec.project_anchors)
	{
		const QPen pen = anchorPen(spec, pal.anchor);
		p.setPen(pen);
		std::set<double> drawn_in_panels;
		for (auto &layer : layers)
		{
			if (!layer.spec->project)
				continue;
			const auto times = layerAnchors(*layer.data, t1, t2);
			for (double t : times)
			{
				double x = timeToX(t);
				if (spec.continuous_anchors)
				{
					p.drawLine(QPointF(x, panels.front().rect.top()), QPointF(x, layer.rect.top()));
				}
				else if (drawn_in_panels.insert(t).second)
				{
					for (auto &slot : panels)
						p.drawLine(QPointF(x, slot.rect.top()), QPointF(x, slot.rect.bottom()));
				}
			}
		}
	}

	// ── Layers ──

	for (auto &slot : layers)
	{
		const QRectF r = slot.rect;
		const auto &td = *slot.data;
		p.setFont(layer_font);
		p.setPen(ink_pen);
		p.setBrush(Qt::NoBrush);

		if (!td.instants)
		{
			for (auto &item : td.items)
			{
				for (double t : {item.start, item.end})
				{
					if (t > t1 && t < t2)
						p.drawLine(QPointF(timeToX(t), r.top()), QPointF(timeToX(t), r.bottom()));
				}
				if (item.text.isEmpty())
					continue;
				double x1 = timeToX((std::max)(item.start, t1));
				double x2 = timeToX((std::min)(item.end, t2));
				double room = x2 - x1 - 0.4 * layer_fs;
				if (room < nfm.horizontalAdvance(QChar(0x2026)))
					continue;
				p.setPen(pal.ink);
				p.drawText(QRectF(x1, r.top(), x2 - x1, r.height()), Qt::AlignCenter,
				           nfm.elidedText(item.text, Qt::ElideRight, room));
				p.setPen(ink_pen);
			}
		}
		else
		{
			const double tick = 0.22 * r.height();
			for (size_t i = 0; i < td.items.size(); i++)
			{
				const double t = td.items[i].start;
				if (t < t1 || t > t2)
					continue;
				const double x = timeToX(t);
				p.setPen(ink_pen);
				p.drawLine(QPointF(x, r.top()), QPointF(x, r.top() + tick));
				p.drawLine(QPointF(x, r.bottom() - tick), QPointF(x, r.bottom()));

				if (td.items[i].text.isEmpty())
					continue;
				// The label may use the room up to halfway to its neighbours.
				double left_room = (i > 0) ? (x - timeToX(td.items[i - 1].start)) / 2 : x - r.left();
				double right_room = (i + 1 < td.items.size()) ? (timeToX(td.items[i + 1].start) - x) / 2 : r.right() - x;
				double room = 2 * (std::min)(left_room, right_room) - 0.3 * layer_fs;
				if (room < nfm.horizontalAdvance(QChar(0x2026)))
					continue;
				p.setPen(pal.ink);
				p.drawText(QRectF(x - room / 2, r.top(), room, r.height()), Qt::AlignCenter,
				           nfm.elidedText(td.items[i].text, Qt::ElideRight, room));
			}
		}

		p.setPen(ink_pen);
		p.drawRect(r);

		if (spec.layer_names)
		{
			p.setPen(pal.ink);
			double room = r.left() - pad - 0.5 * fs;
			p.drawText(QRectF(pad, r.top(), room, r.height()), Qt::AlignRight | Qt::AlignVCenter,
			           nfm.elidedText(td.name, Qt::ElideRight, room));
		}
	}

	// ── Signal panels: frames and y axes ──

	const double title_x = pad + lfm.height() / 2;
	for (auto &slot : panels)
	{
		const QRectF r = slot.rect;
		p.setPen(ink_pen);
		p.setBrush(Qt::NoBrush);
		p.drawRect(r);

		// Tick marks for all ticks; labels that would run into another one are left out, the ends of the axis first.
		p.setFont(tick_font);
		std::vector<const Tick *> order;
		for (auto &tick : slot.ticks) order.push_back(&tick);
		std::stable_sort(order.begin(), order.end(), [&](const Tick *a, const Tick *b) {
			auto is_end = [&](const Tick *t) { return t == &slot.ticks.front() || t == &slot.ticks.back(); };
			return is_end(a) && !is_end(b);
		});
		std::vector<std::pair<double, double>> used; // vertical extents of the labels drawn
		for (const Tick *tick : order)
		{
			double y = slot.y(tick->value);
			if (y < r.top() - 0.01 || y > r.bottom() + 0.01)
				continue;
			p.setPen(ink_pen);
			p.drawLine(QPointF(r.left() - tick_len, y), QPointF(r.left(), y));

			double y1 = y - tfm.height() / 2, y2 = y + tfm.height() / 2;
			bool overlaps = false;
			for (auto &u : used)
				overlaps = overlaps || (y1 < u.second && y2 > u.first);
			if (overlaps)
				continue;
			used.push_back({y1, y2});
			p.setPen(pal.ink);
			double right_edge = r.left() - tick_len - tick_gap;
			p.drawText(QRectF(right_edge - max_tick_w - fs, y1, max_tick_w + fs, tfm.height()),
			           Qt::AlignRight | Qt::AlignVCenter, tick->text);
		}

		// Axis title, rotated, centred on the panel.
		p.save();
		p.setFont(label_font);
		p.setPen(pal.ink);
		p.translate(title_x, r.center().y());
		p.rotate(-90);
		p.drawText(QRectF(-r.height() / 2, -lfm.height() / 2, r.height(), lfm.height()), Qt::AlignCenter, slot.title);
		p.restore();

		// The axis of the pitch overlay, on the right.
		if (slot.overlay)
		{
			p.setFont(tick_font);
			std::vector<std::pair<double, double>> used_right;
			for (size_t i = 0; i < slot.overlay_ticks.size(); i++)
			{
				// The ends first, as on the left.
				size_t k = (i == 0) ? 0 : (i == 1) ? slot.overlay_ticks.size() - 1 : i - 1;
				if (k >= slot.overlay_ticks.size()) continue;
				const auto &tick = slot.overlay_ticks[k];
				double y = slot.overlay_axis.y(tick.value);
				if (!(y >= r.top() - 0.01 && y <= r.bottom() + 0.01))
					continue;
				p.setPen(ink_pen);
				p.drawLine(QPointF(r.right(), y), QPointF(r.right() + tick_len, y));
				double y1 = y - tfm.height() / 2, y2 = y + tfm.height() / 2;
				bool overlaps = false;
				for (auto &u : used_right)
					overlaps = overlaps || (y1 < u.second && y2 > u.first);
				if (overlaps)
					continue;
				used_right.push_back({y1, y2});
				p.setPen(pal.ink);
				p.drawText(QRectF(r.right() + tick_len + tick_gap, y1, max_overlay_tick_w + fs, tfm.height()),
				           Qt::AlignLeft | Qt::AlignVCenter, tick.text);
			}
			p.save();
			p.setFont(label_font);
			p.setPen(pal.ink);
			p.translate(W - pad - lfm.height() / 2, r.center().y());
			p.rotate(90);
			p.drawText(QRectF(-r.height() / 2, -lfm.height() / 2, r.height(), lfm.height()), Qt::AlignCenter,
			           slot.overlay_title);
			p.restore();
		}
	}

	// ── Time axis, under the lowest panel or layer ──

	{
		const double axis_y = !layers.empty() ? layers.back().rect.bottom() : panels.back().rect.bottom();
		p.setFont(tick_font);
		for (auto &tick : time_ticks)
		{
			double x = timeToX(tick.value);
			p.setPen(ink_pen);
			p.drawLine(QPointF(x, axis_y), QPointF(x, axis_y + tick_len));
			p.setPen(pal.ink);
			double w = tfm.horizontalAdvance(tick.text);
			p.drawText(QRectF(x - w / 2 - fs, axis_y + tick_len + tick_gap, w + 2 * fs, tfm.height()),
			           Qt::AlignHCenter | Qt::AlignTop, tick.text);
		}
		p.setFont(label_font);
		p.setPen(pal.ink);
		double title_y = axis_y + tick_len + tick_gap + tfm.height() + 0.3 * fs;
		p.drawText(QRectF(plot_left, title_y, plot_w, lfm.height()), Qt::AlignHCenter | Qt::AlignTop, ftr("Time (s)"));
	}

	p.restore();
}


// ─────────────────────────────────────────────────
//  Export
// ─────────────────────────────────────────────────

QList<FigureFormat> availableFigureFormats()
{
	QList<FigureFormat> formats{FigureFormat::Pdf, FigureFormat::Svg, FigureFormat::Png};
	if (QImageWriter::supportedImageFormats().contains("tiff"))
		formats.append(FigureFormat::Tiff);
	return formats;
}

QString figureFormatFilter(FigureFormat format)
{
	switch (format)
	{
		case FigureFormat::Pdf: return ftr("PDF document (*.pdf)");
		case FigureFormat::Svg: return ftr("SVG image (*.svg)");
		case FigureFormat::Png: return ftr("PNG image (*.png)");
		case FigureFormat::Tiff: return ftr("TIFF image (*.tif *.tiff)");
	}
	return QString();
}

bool figureFormatFromPath(const QString &path, FigureFormat &format)
{
	auto lower = path.toLower();
	if (lower.endsWith(QLatin1String(".pdf"))) format = FigureFormat::Pdf;
	else if (lower.endsWith(QLatin1String(".svg"))) format = FigureFormat::Svg;
	else if (lower.endsWith(QLatin1String(".png"))) format = FigureFormat::Png;
	else if (lower.endsWith(QLatin1String(".tif")) || lower.endsWith(QLatin1String(".tiff"))) format = FigureFormat::Tiff;
	else return false;
	return true;
}

static QImage renderFigureImage(const SignalFigureSpec &spec, const SignalFigureData &data)
{
	const double scale = spec.dpi / 72.0;
	QImage image(qMax(1, int(std::ceil(spec.widthPt() * scale))), qMax(1, int(std::ceil(spec.heightPt() * scale))),
	             QImage::Format_RGB32);
	const int dpm = int(std::round(spec.dpi / 0.0254));
	image.setDotsPerMeterX(dpm);
	image.setDotsPerMeterY(dpm);
	image.fill(figurePalette(spec.colour).background);
	QPainter p(&image);
	p.scale(scale, scale);
	renderSignalFigure(p, spec, data);
	p.end();
	return image;
}

static bool renderFigureSvg(QIODevice *device, const QString &path, const SignalFigureSpec &spec,
                            const SignalFigureData &data)
{
	QSvgGenerator svg;
	if (device)
		svg.setOutputDevice(device);
	else
		svg.setFileName(path);
	// The painter draws in points (the view box); the size is given at 720 dpi, so that its rounding to whole units
	// does not change the physical size of the figure noticeably.
	svg.setResolution(720);
	svg.setSize(QSize(int(std::round(spec.widthPt() * 10)), int(std::round(spec.heightPt() * 10))));
	svg.setViewBox(QRectF(0, 0, spec.widthPt(), spec.heightPt()));
	svg.setTitle(spec.title);
	svg.setDescription(QStringLiteral("Phonometrica"));
	QPainter p;
	if (!p.begin(&svg))
		return false;
	renderSignalFigure(p, spec, data);
	return p.end();
}

bool saveSignalFigure(const QString &path, FigureFormat format, const SignalFigureSpec &spec,
                      const SignalFigureData &data, QString *error)
{
	auto fail = [&](const QString &message) {
		if (error) *error = message;
		return false;
	};

	switch (format)
	{
		case FigureFormat::Pdf:
		{
			QPdfWriter writer(path);
			writer.setCreator(QStringLiteral("Phonometrica"));
			writer.setTitle(spec.title);
			// High enough that coordinates are exact; images keep their own resolution.
			writer.setResolution(1200);
			QPageSize page(QSizeF(spec.widthPt(), spec.heightPt()), QPageSize::Point, QString(), QPageSize::ExactMatch);
			writer.setPageSize(page);
			writer.setPageMargins(QMarginsF(0, 0, 0, 0));
			QPainter p;
			if (!p.begin(&writer))
				return fail(ftr("Could not write %1").arg(path));
			p.scale(writer.resolution() / 72.0, writer.resolution() / 72.0);
			renderSignalFigure(p, spec, data);
			if (!p.end())
				return fail(ftr("Could not write %1").arg(path));
			return true;
		}
		case FigureFormat::Svg:
			if (!renderFigureSvg(nullptr, path, spec, data))
				return fail(ftr("Could not write %1").arg(path));
			return true;
		case FigureFormat::Png:
		case FigureFormat::Tiff:
		{
			QImage image = renderFigureImage(spec, data);
			QImageWriter writer(path, format == FigureFormat::Png ? "png" : "tiff");
			if (format == FigureFormat::Tiff)
				writer.setCompression(1); // LZW
			if (!writer.write(image))
				return fail(ftr("Could not write %1: %2").arg(path, writer.errorString()));
			return true;
		}
	}
	return fail(ftr("Unknown format"));
}

QMimeData *signalFigureMimeData(const SignalFigureSpec &spec, const SignalFigureData &data)
{
	auto *mime = new QMimeData;
	mime->setImageData(renderFigureImage(spec, data));

	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	if (renderFigureSvg(&buffer, QString(), spec, data))
		mime->setData(QStringLiteral("image/svg+xml"), bytes);

	return mime;
}

} // namespace phonometrica
