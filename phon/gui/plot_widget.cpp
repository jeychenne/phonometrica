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
 * Created: 30/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <array>
#include <cmath>
#include <algorithm>
#include <functional>
#include <map>
#include <tuple>
#include <QMouseEvent>
#include <QToolTip>
#include <QPainter>
#include <QImage>
#include <QPainterPath>
#include <Eigen/Dense>
#include <phon/gui/eda_stats.hpp>
#include <phon/gui/plot_widget.hpp>
#include <phon/gui/theme/plot_palette.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// ── Colors and layout ───────────────────────────────────────────────

// Colours come from the PlotPalette in use: the theme's on screen, always the light one for exported figures
// (see PaletteScope in rebuildCache() and the save* functions).
static const PlotPalette *s_palette = nullptr;
static QString s_family;   // of the font; empty: that of the application

// The place of the plot on a page that contains several figures, which nothing may leave; null for a plot of its own.
static QRect s_place;

static void clip_to(QPainter &p, const QRect &frame)
{
	p.setClipRect(s_place.isNull() ? frame : frame & s_place);
}

static void unclip(QPainter &p)
{
	if (s_place.isNull()) p.setClipping(false);
	else p.setClipRect(s_place);
}

static const PlotPalette &pal()
{
	return s_palette ? *s_palette : plotPalette(false);
}

namespace {

// Selects the palette and the font for the duration of one rendering.
struct PaletteScope
{
	const PlotPalette *saved;
	QString saved_family;
	explicit PaletteScope(const PlotPalette &p, const QString &family = QString()) : saved(s_palette), saved_family(s_family)
	{
		s_palette = &p;
		s_family = family;
	}
	~PaletteScope()
	{
		s_palette = saved;
		s_family = saved_family;
	}
};

} // namespace

// The sizes of the texts of a plot, in units of the drawing: text of the axes and legends, small text (captions, labels of
// points), title, and names on the means. The rest of the layout (margins, gaps, markers) is designed for these sizes. For
// another text size, the whole drawing is scaled (see PlotWidget::setTextStyle).
static constexpr int TEXT_SIZE = 11;
static constexpr int SMALL_SIZE = 10;
static constexpr int TITLE_SIZE = 13;
static constexpr int MEAN_SIZE = 16;

static QFont plot_font(int size, bool bold = false)
{
	QFont font;
	if (!s_family.isEmpty()) font.setFamily(s_family);
	font.setPixelSize(size);
	if (bold) font.setBold(true);
	return font;
}

// The colour of a group, by its index in the legend.
static QColor group_color(int index)
{
	const auto &groups = pal().groups;
	return groups[size_t(std::max(index, 0)) % groups.size()];
}

// A colour given by the caller, in gray if the other ones are.
static QColor fixed_color(const QColor &color)
{
	return pal().gray ? QColor::fromRgb(qGray(color.rgb()), qGray(color.rgb()), qGray(color.rgb())) : color;
}

// Pen styles for the style dimension (condition).
static const Qt::PenStyle STYLE_PENS[] = {
	Qt::SolidLine, Qt::DashLine, Qt::DashDotLine, Qt::DotLine
};
static constexpr int NUM_STYLE_PENS = 4;

int PlotWidget::styleCount()
{
	return NUM_STYLE_PENS;
}

// The pen of a curve with a style (-1: none, a solid line). The dashes have flat ends, or they would run into each other.
static QPen style_pen(const QColor &color, double width, int style_index)
{
	QPen pen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	if (style_index > 0 && style_index % NUM_STYLE_PENS != 0)
	{
		pen.setStyle(STYLE_PENS[style_index % NUM_STYLE_PENS]);
		pen.setCapStyle(Qt::FlatCap);
	}
	return pen;
}

// Draw a caption at the top of a plot, centered. If it is wider than the plot, it is written in smaller letters, and cut
// if these are still too large.
static void draw_caption(QPainter &p, const QString &caption, int left, int top, int width)
{
	QFont font = plot_font(SMALL_SIZE);
	font.setItalic(true);
	const int room = width - 8;
	QString text = caption;
	for (int size = SMALL_SIZE; ; size--)
	{
		font.setPixelSize(size);
		QFontMetrics fm(font);
		if (size == 8) text = fm.elidedText(caption, Qt::ElideRight, room);
		if (size > 8 && fm.horizontalAdvance(text) > room) continue;
		p.setFont(font);
		p.setPen(pal().muted);
		p.drawText(left + (width - fm.horizontalAdvance(text)) / 2, top + fm.ascent() + 2, text);
		return;
	}
}

// Fill alpha values per style index (decreasing so overlapping ellipses remain readable).
static const int FILL_ALPHAS[] = { 30, 18, 12, 8 };

static constexpr int MARGIN_LEFT   = 65;
static constexpr int MARGIN_RIGHT  = 20;
static constexpr int MARGIN_TOP    = 30;
static constexpr int MARGIN_BOTTOM = 45;

static constexpr double POINT_RADIUS = 2.5;
static constexpr double MEAN_MARKER_SIZE = 5.0;

static constexpr int ELLIPSE_SEGMENTS = 64;

static constexpr int COLOR_BAR_GAP = 12;         // between the plot and its color bar
static constexpr int COLOR_BAR_WIDTH = 14;
static constexpr int FACET_HEADER_HEIGHT = 18;   // the title of a panel


// ── Continuous colors ───────────────────────────────────────────────

static QColor mix_colors(const QColor &a, const QColor &b, double t)
{
	auto mix = [t](int from, int to) { return int(std::lround(from + (to - from) * t)); };
	return QColor(mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue()));
}

// Viridis (matplotlib's perceptually uniform sequential map), piecewise
// linear through nine anchors; t in [0, 1].
static QColor viridis(double t)
{
	static const QColor anchors[9] = {
		{68, 1, 84}, {71, 44, 122}, {59, 81, 139}, {44, 113, 142}, {33, 144, 141},
		{39, 173, 129}, {92, 200, 99}, {170, 220, 50}, {253, 231, 37}
	};
	if (!(t >= 0)) t = 0;
	if (t > 1) t = 1;
	const double pos = t * 8.0;
	const int i = std::min(7, (int) std::floor(pos));
	return mix_colors(anchors[i], anchors[i + 1], pos - i);
}

// The color of a value at t in [0, 1] of a continuous scale: viridis, or with a gray palette, a gray that stands out more
// and more from the background.
static QColor continuous_color(double t)
{
	if (!pal().gray) return viridis(t);
	return mix_colors(pal().background, pal().emphasis, 0.15 + 0.85 * t);
}

// A vertical color bar in its frame; color(t) is the color at t in [0, 1] from the bottom.
static void draw_color_bar(QPainter &p, const QRect &rect, const std::function<QColor(double)> &color)
{
	QImage bar(1, 256, QImage::Format_ARGB32);
	for (int i = 0; i < 256; i++) bar.setPixelColor(0, 255 - i, color(i / 255.0));
	p.save();
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.drawImage(QRectF(rect), bar);
	p.restore();
	p.setPen(QPen(pal().axis, 1));
	p.setBrush(Qt::NoBrush);
	p.drawRect(rect);
}


// ── Axis tick helpers ───────────────────────────────────────────────

// Labels drawn one after the other along an axis. A label that would touch the last one drawn is left out.
struct LabelRow
{
	double from = 0, to = 0;
	bool any = false;

	bool place(double a, double b)
	{
		if (any && a < to && b > from) return false;
		from = a; to = b; any = true;
		return true;
	}
	// A label of width w centred on x, at least 4 pixels from the last one.
	bool placeX(double x, int w) { return place(x - w / 2.0 - 2, x + w / 2.0 + 2); }
	// A number centred on y: the digits of the 11-pixel font are 8 pixels high.
	bool placeY(double y) { return place(y - 5.5, y + 5.5); }
};

// One tick in how many has a label, so that the labels do not touch: their spacing and the room that each needs are in
// pixels.
static int label_every(double spacing, double needed)
{
	for (int every : { 1, 2, 5, 10 })
		if (spacing * every >= needed) return every;
	return 20;
}

// The names of categories under an axis, each centred on its slot, between min_x and max_x. If some of them would
// touch, the names that are wider than a slot are shortened.
static void draw_category_labels(QPainter &p, const QFontMetrics &fm, const std::vector<QString> &labels,
                                 const std::function<double(int)> &centre, double slot, int baseline,
                                 double min_x, double max_x)
{
	bool touch = false;
	double last = min_x;
	for (int i = 0; i < (int) labels.size() && !touch; i++)
	{
		const double half = fm.horizontalAdvance(labels[i]) / 2.0;
		touch = centre(i) - half < last || centre(i) + half > max_x;
		last = centre(i) + half + 4;
	}
	LabelRow row;
	for (int i = 0; i < (int) labels.size(); i++)
	{
		const QString text = touch ? fm.elidedText(labels[i], Qt::ElideRight, std::max(0, int(slot) - 4)) : labels[i];
		const int w = fm.horizontalAdvance(text);
		if (!text.isEmpty() && row.placeX(centre(i), w - 2)) p.drawText(int(centre(i)) - w / 2, baseline, text);
	}
}

// The frame of a plot, on which its axes are drawn. It sets the pen of the axes and the font of their labels.
static QFontMetrics draw_frame(QPainter &p, int left, int top, int pw, int ph)
{
	p.setPen(QPen(pal().axis, 1));
	p.setBrush(Qt::NoBrush);
	p.drawRect(left, top, pw, ph);

	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	return QFontMetrics(font);
}

// The name of an axis, under the tick labels or on the left of the plot.
static void draw_x_name(QPainter &p, const QFontMetrics &fm, const QString &name, int left, int pw, int bottom)
{
	const int tw = fm.horizontalAdvance(name);
	p.drawText(left + (pw - tw) / 2, bottom + MARGIN_BOTTOM - 4, name);
}

static void draw_y_name(QPainter &p, const QFontMetrics &fm, const QString &name, int top, int ph, int x = 14)
{
	p.save();
	p.translate(x, top + ph / 2);
	p.rotate(-90);
	const int tw = fm.horizontalAdvance(name);
	p.drawText(-tw / 2, 0, name);
	p.restore();
}

// Whether each tick of a logarithmic axis has a label: those of the first rank come first, and the labels do not touch.
static std::vector<bool> labels_by_rank(const Axis &axis, const std::vector<Axis::Tick> &ticks,
                                        const std::function<double(const QString &)> &extent)
{
	std::vector<bool> shown(ticks.size(), false);
	std::vector<std::pair<double, double>> taken;
	for (int rank = 0; rank < 3; rank++)
		for (size_t i = 0; i < ticks.size(); i++)
		{
			if (ticks[i].rank != rank) continue;
			const double at = axis(ticks[i].value), half = extent(ticks[i].label) / 2;
			shown[i] = std::none_of(taken.begin(), taken.end(), [&](auto &t) { return at - half < t.second && at + half > t.first; });
			if (shown[i]) taken.emplace_back(at - half, at + half);
		}
	return shown;
}

// The grid, the ticks and the tick labels of the axis under a frame, and of the axis on its left.
static void draw_x_axis(QPainter &p, const QFontMetrics &fm, const Axis &axis, int left, int top, int pw, int ph,
                        bool labels = true)
{
	const int right = left + pw, bottom = top + ph;
	const auto ticks = axis.ticks();
	p.setPen(QPen(pal().grid, 1, Qt::DotLine));
	for (auto &tick : ticks)
	{
		const double x = axis(tick.value);
		if (x > left + 1 && x < right - 1) p.drawLine(QPointF(x, top), QPointF(x, bottom));
	}

	p.setPen(QPen(pal().axis, 1));
	auto width = [&fm](const QString &label) { return fm.horizontalAdvance(label); };
	const double spacing = axis.spacing();
	const int every = spacing > 0 ? label_every(std::abs(axis(spacing) - axis(0)), axis.labelWidth(width) + 4) : 1;
	std::vector<bool> shown;
	if (spacing <= 0)
	{
		shown = labels_by_rank(axis, ticks, [&](const QString &label) { return width(label) + 6.0; });
	}
	else
	{
		for (auto &tick : ticks) shown.push_back(std::lround(tick.value / spacing) % every == 0);
		if (ticks.size() >= 2 && std::count(shown.begin(), shown.end(), true) < 2)
		{
			// Round labels are too far apart for this range: those of the first and of the last ticks if there is room for them
			// both, or a single one.
			std::fill(shown.begin(), shown.end(), false);
			const double distance = std::abs(axis(ticks.back().value) - axis(ticks.front().value));
			if (distance >= axis.labelWidth(width) + 4) shown.front() = shown.back() = true;
			else shown[ticks.size() / 2] = true;
		}
	}
	for (size_t i = 0; i < ticks.size(); i++)
	{
		const double x = axis(ticks[i].value);
		if (x < left - 2 || x > right + 2) continue;
		p.drawLine(QPointF(x, bottom), QPointF(x, bottom + 4));
		if (!labels || !shown[i]) continue;
		p.drawText(int(x) - width(ticks[i].label) / 2, bottom + 4 + fm.ascent() + 2, ticks[i].label);
	}
}

static void draw_y_axis(QPainter &p, const QFontMetrics &fm, const Axis &axis, int left, int top, int pw, int ph,
                        bool labels = true)
{
	const int right = left + pw, bottom = top + ph;
	const auto ticks = axis.ticks();
	p.setPen(QPen(pal().grid, 1, Qt::DotLine));
	for (auto &tick : ticks)
	{
		const double y = axis(tick.value);
		if (y > top + 1 && y < bottom - 1) p.drawLine(QPointF(left, y), QPointF(right, y));
	}

	p.setPen(QPen(pal().axis, 1));
	LabelRow row;
	std::vector<bool> shown;
	if (axis.scale == AxisScale::Log) shown = labels_by_rank(axis, ticks, [](const QString &) { return 11.0; });
	for (size_t i = 0; i < ticks.size(); i++)
	{
		const double y = axis(ticks[i].value);
		if (y < top - 2 || y > bottom + 2) continue;
		p.drawLine(QPointF(left - 4, y), QPointF(left, y));
		if (!labels || (shown.empty() ? !row.placeY(y) : !shown[i])) continue;
		const QString &label = ticks[i].label;
		p.drawText(left - 6 - fm.horizontalAdvance(label), int(y) + fm.ascent() / 2 - 1, label);
	}
}

static void axis_range(const std::vector<double> &vals, double &lo, double &hi)
{
	if (vals.empty()) { lo = 0; hi = 1; return; }
	lo = *std::min_element(vals.begin(), vals.end());
	hi = *std::max_element(vals.begin(), vals.end());

	double range = hi - lo;
	if (range < 1e-10) range = 1.0;
	double pad = range * 0.06;
	lo -= pad;
	hi += pad;
}


// ── Constructor ─────────────────────────────────────────────────────

PlotWidget::PlotWidget(QWidget *parent) : QWidget(parent)
{
	// The plot is cached with the theme's colours: redraw it when the theme changes.
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		m_cache_valid = false;
		update();
	});

	setMinimumSize(200, 150);
	// Enable hover tracking so we can change the cursor when over a clickable
	// point even before the user presses a button.
	setMouseTracking(true);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}


// ── Marker shapes ───────────────────────────────────────────────────

void PlotWidget::drawMarker(QPainter &p, double px, double py, double r, int style_index)
{
	switch (style_index % NUM_STYLE_PENS)
	{
	case 0: // circle
		p.drawEllipse(QPointF(px, py), r, r);
		break;
	case 1: // triangle-up
	{
		double h = r * 1.15;
		QPointF pts[3] = {
			{px, py - h},
			{px - h, py + h * 0.6},
			{px + h, py + h * 0.6}
		};
		p.drawPolygon(pts, 3);
		break;
	}
	case 2: // diamond
	{
		double d = r * 1.1;
		QPointF pts[4] = {
			{px, py - d},
			{px + d, py},
			{px, py + d},
			{px - d, py}
		};
		p.drawPolygon(pts, 4);
		break;
	}
	case 3: // square
	{
		double s = r * 0.9;
		p.drawRect(QRectF(px - s, py - s, 2 * s, 2 * s));
		break;
	}
	}
}


// ── Public setters ──────────────────────────────────────────────────

void PlotWidget::setData(std::vector<double> x, std::vector<double> y,
                          const QString &x_label, const QString &y_label,
                          const QString &title, RefLine ref,
                          bool reverse_x, bool reverse_y,
                          std::vector<QString> point_labels,
                          std::vector<intptr_t> source_rows)
{
	m_loess_single_done = false;
	m_contours.clear();
	m_mode = Mode::Scatter;
	m_x = std::move(x);
	m_y = std::move(y);
	m_guide_lines.clear();
	m_point_labels = std::move(point_labels);
	m_source_rows = std::move(source_rows);
	m_point_values.clear();
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_ref_line = ref;
	m_reverse_x = reverse_x;
	m_reverse_y = reverse_y;
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_use_labels = !m_point_labels.empty();
	m_cache_valid = false;
	update();
}

void PlotWidget::setGroupedScatterData(std::vector<QString> groups,
                                        std::vector<double> x, std::vector<double> y,
                                        const QString &x_label, const QString &y_label,
                                        const QString &title,
                                        bool show_means, bool show_ellipses,
                                        double chi2_scale,
                                        bool reverse_x, bool reverse_y,
                                        std::vector<QString> point_labels,
                                        std::vector<QString> style_groups,
                                        std::vector<intptr_t> source_rows,
                                        bool show_regression_lines,
                                        const std::vector<QString> &group_levels,
                                        const std::vector<QString> &style_levels)
{
	m_mode = Mode::GroupedScatter;
	m_paths = false;
	m_path_caption.clear();
	m_group_data = buildGroups(groups, x, y, chi2_scale, point_labels,
	                           style_groups, source_rows, group_levels, style_levels);
	// The legend lists the groups in the order of m_group_data.
	if (!group_levels.empty() || !style_levels.empty())
		std::stable_sort(m_group_data.begin(), m_group_data.end(), [](const GroupData &a, const GroupData &b) {
			return std::tie(a.color_index, a.style_index) < std::tie(b.color_index, b.style_index);
		});
	m_show_means = show_means;
	m_show_ellipses = show_ellipses;
	m_show_group_regression = show_regression_lines;
	m_use_labels = !point_labels.empty();
	m_reverse_x = reverse_x;
	m_reverse_y = reverse_y;
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_point_labels.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_show_regression = false;
	m_show_density = false;
	m_density_curves.clear();

	// Build legend label lists.
	m_color_labels.clear();
	m_style_labels.clear();

	if (!style_groups.empty())
	{
		// Extract unique base-group labels and style labels preserving insertion order.
		// We reconstruct from the group_data's color_index and style_index.
		std::map<int, QString> color_map, style_map;
		for (auto &gd : m_group_data) {
			if (color_map.find(gd.color_index) == color_map.end()) {
				// The label contains "base\x1Fstyle"; extract the base part.
				int sep = gd.label.indexOf(QChar(0x1F));
				color_map[gd.color_index] = (sep >= 0) ? gd.label.left(sep) : gd.label;
			}
			if (style_map.find(gd.style_index) == style_map.end()) {
				int sep = gd.label.indexOf(QChar(0x1F));
				style_map[gd.style_index] = (sep >= 0) ? gd.label.mid(sep + 1) : gd.label;
			}
		}
		// Convert maps (sorted by index) to vectors.
		for (auto &kv : color_map) m_color_labels.push_back(kv.second);
		for (auto &kv : style_map) m_style_labels.push_back(kv.second);
	}

	m_cache_valid = false;
	update();
}

void PlotWidget::setPathData(std::vector<GroupData> groups, std::vector<QString> color_labels,
                             std::vector<QString> style_labels, const QString &x_label, const QString &y_label,
                             const QString &title, const QString &caption, bool show_ellipses,
                             bool reverse_x, bool reverse_y)
{
	setGroupedScatterData({}, {}, {}, x_label, y_label, title, /*show_means=*/false, show_ellipses, 1.0, reverse_x, reverse_y);
	m_group_data = std::move(groups);
	m_color_labels = std::move(color_labels);
	m_style_labels = std::move(style_labels);
	m_path_caption = caption;
	m_paths = true;
}

void PlotWidget::GroupData::extendRange(bool with_ellipse, double &xlo, double &xhi, double &ylo, double &yhi) const
{
	auto extend = [&](double cx, double cy, double dx, double dy) {
		xlo = std::min(xlo, cx - dx); xhi = std::max(xhi, cx + dx);
		ylo = std::min(ylo, cy - dy); yhi = std::max(yhi, cy + dy);
	};
	for (size_t i = 0; i < path_x.size(); i++) extend(path_x[i], path_y[i], 0, 0);
	for (auto &track : path_tracks)
		for (size_t i = 0; i < track.x.size(); i++) extend(track.x[i], track.y[i], 0, 0);
	if (with_ellipse && ellipse_valid)
	{
		const double c = std::cos(ellipse_angle), s = std::sin(ellipse_angle);
		extend(mean_x, mean_y, std::hypot(ellipse_a * c, ellipse_b * s), std::hypot(ellipse_a * s, ellipse_b * c));
	}
}

void PlotWidget::setBoxPlotData(std::vector<QString> groups, std::vector<double> values,
                                 const QString &x_label, const QString &y_label,
                                 const QString &title,
                                 std::vector<intptr_t> source_rows,
                                 std::vector<QString> style_groups,
                                 bool show_mean,
                                 const std::vector<QString> &group_levels,
                                 const std::vector<QString> &style_levels)
{
	m_mode = Mode::BoxPlot;
	m_boxes = computeBoxStats(groups, values, source_rows, style_groups, style_levels);
	m_show_means = show_mean;
	// The clusters of boxes are drawn in the order of m_boxes.
	if (!group_levels.empty())
	{
		auto rank = [&](const BoxStats &box) {
			return std::find(group_levels.begin(), group_levels.end(), box.primary_label) - group_levels.begin();
		};
		std::stable_sort(m_boxes.begin(), m_boxes.end(), [&](const BoxStats &a, const BoxStats &b) { return rank(a) < rank(b); });
	}

	// Discover unique secondary levels in first-seen order — this drives the
	// legend and the color palette indices. Empty when no style_groups were
	// supplied (the renderer falls back to the single-color pal().box_fill path).
	m_box_secondary_labels.clear();
	if (!style_groups.empty())
	{
		std::map<QString, int> idx;
		for (auto &level : style_levels) idx.emplace(level, (int)idx.size());
		m_box_secondary_labels = style_levels;
		size_t n = std::min(groups.size(), std::min(values.size(), style_groups.size()));
		for (size_t i = 0; i < n; i++) {
			if (idx.find(style_groups[i]) == idx.end()) {
				idx[style_groups[i]] = (int)m_box_secondary_labels.size();
				m_box_secondary_labels.push_back(style_groups[i]);
			}
		}
	}

	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_source_rows.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_cache_valid = false;
	update();
}

void PlotWidget::setScatter3DData(std::vector<Scatter3DGroup> groups,
                                  const QString &x_label, const QString &y_label, const QString &z_label,
                                  const QString &title,
                                  bool reverse_x, bool reverse_y, bool reverse_z,
                                  bool show_means, bool show_legend,
                                  bool show_ellipsoids, double ellipsoid_scale)
{
	// Start from a clean state; the view (rotation) is kept, so that changing a variable does not lose it.
	clear();
	m_mode = Mode::Scatter3D;
	m_s3_groups = std::move(groups);
	m_x_label = x_label;
	m_y_label = y_label;
	m_s3_z_label = z_label;
	m_title = title;
	m_s3_reverse[0] = reverse_x;
	m_s3_reverse[1] = reverse_y;
	m_s3_reverse[2] = reverse_z;
	m_s3_show_means = show_means;
	m_s3_show_legend = show_legend;
	m_s3_show_ellipsoids = show_ellipsoids;
	m_s3_ellipsoid_scale = ellipsoid_scale;
	m_cache_valid = false;
	update();
}

void PlotWidget::resetView3D()
{
	m_s3_yaw = S3_YAW;
	m_s3_pitch = S3_PITCH;
	m_cache_valid = false;
	update();
}

void PlotWidget::setView3D(double yaw, double pitch)
{
	m_s3_yaw = yaw;
	m_s3_pitch = std::clamp(pitch, -1.5, 1.5);
	m_cache_valid = false;
	update();
}

void PlotWidget::renderScatter3D(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_s3_groups.empty()) return;

	// ── Data ranges, padded; each axis is mapped to [-1, 1] (reversed if asked) ──
	double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
	for (auto &g : m_s3_groups)
	{
		const std::vector<double> *axes[3] = { &g.x, &g.y, &g.z };
		for (int a = 0; a < 3; a++)
			for (double v : *axes[a])
				if (std::isfinite(v)) { lo[a] = std::min(lo[a], v); hi[a] = std::max(hi[a], v); }
	}
	for (int a = 0; a < 3; a++)
	{
		if (lo[a] > hi[a]) return;
		if (hi[a] <= lo[a]) { lo[a] -= 1; hi[a] += 1; }
		double pad = (hi[a] - lo[a]) * 0.05;
		lo[a] -= pad;
		hi[a] += pad;
	}
	auto norm = [&](int a, double v) {
		double t = 2.0 * (v - lo[a]) / (hi[a] - lo[a]) - 1.0;
		return m_s3_reverse[a] ? -t : t;
	};

	// ── Orthographic projection: yaw about the vertical axis, then pitch; larger depth = nearer ──
	const double cy_ = std::cos(m_s3_yaw), sy_ = std::sin(m_s3_yaw);
	const double cp = std::cos(m_s3_pitch), sp = std::sin(m_s3_pitch);
	const double S = std::min(pw, ph) / 3.0;
	const double cx0 = left + pw / 2.0, cy0 = top + ph / 2.0 + 6;
	struct Proj { QPointF pt; double depth; };
	auto project = [&](double a, double b, double c) -> Proj {
		double a1 = a * cy_ + c * sy_;
		double c1 = -a * sy_ + c * cy_;
		double b2 = b * cp - c1 * sp;
		double c2 = b * sp + c1 * cp;
		return { QPointF(cx0 + a1 * S, cy0 - b2 * S), c2 };
	};

	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	renderTitle(p, left, pw, top);

	// ── Box: the 12 edges of the cube, the hidden ones dotted ──
	const double corners[8][3] = { {-1,-1,-1}, {1,-1,-1}, {-1,1,-1}, {1,1,-1}, {-1,-1,1}, {1,-1,1}, {-1,1,1}, {1,1,1} };
	const int edges[12][2] = { {0,1}, {2,3}, {4,5}, {6,7}, {0,2}, {1,3}, {4,6}, {5,7}, {0,4}, {1,5}, {2,6}, {3,7} };
	Proj pc[8];
	for (int i = 0; i < 8; i++) pc[i] = project(corners[i][0], corners[i][1], corners[i][2]);
	// The corner farthest from the viewer: the three edges that meet there are behind the points.
	int far_corner = 0;
	for (int i = 1; i < 8; i++) if (pc[i].depth < pc[far_corner].depth) far_corner = i;
	for (auto &e : edges)
	{
		bool hidden = (e[0] == far_corner || e[1] == far_corner);
		p.setPen(QPen(hidden ? pal().grid : pal().axis, 1, hidden ? Qt::DotLine : Qt::SolidLine));
		p.drawLine(pc[e[0]].pt, pc[e[1]].pt);
	}

	// ── Axes: ticks and labels on an outer edge of the box for each axis ──
	// X and Z: the bottom edge (b = -1) parallel to the axis that is lowest on the screen. Y: the vertical edge
	// furthest to the left.
	auto edge_choice = [&](int axis) {
		// Returns the fixed coordinates of the two other axes for the chosen edge.
		double best_score = -1e300;
		double fixed[3] = { 0, 0, 0 };
		for (int s1 = -1; s1 <= 1; s1 += 2)
		{
			for (int s2 = -1; s2 <= 1; s2 += 2)
			{
				double c[3];
				int o1 = (axis + 1) % 3, o2 = (axis + 2) % 3;
				c[axis] = 0;
				c[o1] = s1;
				c[o2] = s2;
				if (axis != 1 && c[1] != -1) continue;   // X and Z: on the bottom face
				Proj m = project(c[0], c[1], c[2]);
				double score = (axis == 1) ? -m.pt.x() : m.pt.y();
				if (score > best_score) { best_score = score; fixed[0] = c[0]; fixed[1] = c[1]; fixed[2] = c[2]; }
			}
		}
		return std::array<double, 3>{ fixed[0], fixed[1], fixed[2] };
	};
	const QString axis_labels[3] = { m_x_label, m_y_label, m_s3_z_label };
	QPointF centre = project(0, 0, 0).pt;
	for (int axis = 0; axis < 3; axis++)
	{
		auto fixed = edge_choice(axis);
		auto at = [&](double t) { double c[3] = { fixed[0], fixed[1], fixed[2] }; c[axis] = t; return project(c[0], c[1], c[2]).pt; };
		QPointF mid = at(0);
		QPointF out = mid - centre;
		double len = std::hypot(out.x(), out.y());
		out = (len > 1e-9) ? out / len : QPointF(0, 1);

		double range = hi[axis] - lo[axis];
		double tick = niceTick(range);
		double v0 = std::ceil(lo[axis] / tick) * tick;
		p.setPen(QPen(pal().axis, 1));
		for (double v = v0; v <= hi[axis] + tick * 1e-9; v += tick)
		{
			QPointF q = at(norm(axis, v));
			p.drawLine(q, q + out * 4);
			QString label = QString::number(std::round(v / tick) * tick, 'g', 5);
			int lw = fm.horizontalAdvance(label);
			QPointF tq = q + out * 14;
			p.drawText(QPointF(tq.x() - lw / 2.0, tq.y() + fm.ascent() / 2.0 - 1), label);
		}
		QFont bold = font;
		bold.setBold(true);
		p.setFont(bold);
		QFontMetrics bfm(bold);
		// Past the tick labels: further along the outward direction by half the title's extent in that direction.
		int tw = bfm.horizontalAdvance(axis_labels[axis]);
		double extent = std::abs(out.x()) * tw / 2.0 + std::abs(out.y()) * bfm.height() / 2.0;
		double tick_extent = std::abs(out.x()) * fm.horizontalAdvance(QStringLiteral("00000")) / 2.0
		                   + std::abs(out.y()) * fm.height() / 2.0;
		QPointF lq = mid + out * (14 + tick_extent + 6 + extent);
		p.drawText(QPointF(lq.x() - tw / 2.0, lq.y() + bfm.ascent() / 2.0), axis_labels[axis]);
		p.setFont(font);
	}

	// ── Confidence ellipsoids, behind the points ──
	// In the normalized coordinates of the box (each axis mapped to [-1, 1], an affine map with factor d_a), the
	// ellipsoid of a group is mu + A u, |u| = 1, with A = V diag(k sqrt(lambda)) from the eigen decomposition of its
	// covariance D Sigma D. Its outline on screen is the ellipse mu' + P A u, P the two screen rows of the rotation:
	// exact under an orthographic projection. Its three principal rings give a sense of its orientation in depth.
	if (m_s3_show_ellipsoids && m_s3_ellipsoid_scale > 0)
	{
		double d[3];
		for (int a = 0; a < 3; a++) d[a] = (m_s3_reverse[a] ? -2.0 : 2.0) / (hi[a] - lo[a]);
		// Rows of the rotation that give the screen coordinates (a1 across, b2 up).
		Eigen::Matrix<double, 2, 3> P;
		P << cy_, 0, sy_,
		     sp * sy_, cp, -sp * cy_;
		for (auto &gr : m_s3_groups)
		{
			size_t n = std::min({ gr.x.size(), gr.y.size(), gr.z.size() });
			std::vector<Eigen::Vector3d> pts;
			for (size_t i = 0; i < n; i++)
				if (std::isfinite(gr.x[i]) && std::isfinite(gr.y[i]) && std::isfinite(gr.z[i]))
					pts.emplace_back(norm(0, gr.x[i]), norm(1, gr.y[i]), norm(2, gr.z[i]));
			if (pts.size() < 4) continue;
			Eigen::Vector3d mu = Eigen::Vector3d::Zero();
			for (auto &q : pts) mu += q;
			mu /= double(pts.size());
			Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
			for (auto &q : pts) cov += (q - mu) * (q - mu).transpose();
			cov /= double(pts.size() - 1);
			Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> es(cov);
			if (es.info() != Eigen::Success) continue;
			Eigen::Vector3d lambda = es.eigenvalues().cwiseMax(0.0);
			Eigen::Matrix3d A = es.eigenvectors() * (lambda.cwiseSqrt() * m_s3_ellipsoid_scale).asDiagonal();

			QColor c = group_color(gr.color_index);
			Proj centre3 = project(mu[0], mu[1], mu[2]);
			auto screen = [&](const Eigen::Vector2d &v) {
				return QPointF(centre3.pt.x() + v[0] * S, centre3.pt.y() - v[1] * S);
			};

			// Outline: the image of the unit circle by L, with L L' = (PA)(PA)'.
			Eigen::Matrix2d M = (P * A) * (P * A).transpose();
			Eigen::SelfAdjointEigenSolver<Eigen::Matrix2d> es2(M);
			Eigen::Matrix2d L = es2.eigenvectors() * es2.eigenvalues().cwiseMax(0.0).cwiseSqrt().asDiagonal();
			QPolygonF outline;
			const int K = 72;
			for (int t = 0; t < K; t++)
			{
				double th = 2 * M_PI * t / K;
				outline << screen(L * Eigen::Vector2d(std::cos(th), std::sin(th)));
			}
			QColor fill = c;
			fill.setAlpha(28);
			QColor edge = c;
			edge.setAlpha(170);
			p.setPen(QPen(edge, 1.3));
			p.setBrush(fill);
			p.drawPolygon(outline);

			// Principal rings.
			QColor ring = c;
			ring.setAlpha(90);
			p.setPen(QPen(ring, 0.9));
			p.setBrush(Qt::NoBrush);
			for (int i = 0; i < 3; i++)
			{
				int j = (i + 1) % 3;
				QPolygonF r;
				for (int t = 0; t <= K; t++)
				{
					double th = 2 * M_PI * t / K;
					Eigen::Vector3d v = A.col(i) * std::cos(th) + A.col(j) * std::sin(th);
					r << screen(P * v);
				}
				p.drawPolyline(r);
			}
		}
	}

	// ── Points, far to near; nearer ones slightly larger and more opaque ──
	struct Item { QPointF pt; double depth; int g; size_t i; };
	std::vector<Item> items;
	for (int g = 0; g < (int) m_s3_groups.size(); g++)
	{
		auto &gr = m_s3_groups[(size_t) g];
		size_t n = std::min({ gr.x.size(), gr.y.size(), gr.z.size() });
		for (size_t i = 0; i < n; i++)
		{
			if (!std::isfinite(gr.x[i]) || !std::isfinite(gr.y[i]) || !std::isfinite(gr.z[i])) continue;
			Proj q = project(norm(0, gr.x[i]), norm(1, gr.y[i]), norm(2, gr.z[i]));
			items.push_back({ q.pt, q.depth, g, i });
		}
	}
	std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.depth < b.depth; });
	const double dmax = std::sqrt(3.0);
	QFont sym_font = font;
	sym_font.setBold(true);
	sym_font.setPixelSize(TEXT_SIZE);
	for (auto &it : items)
	{
		auto &gr = m_s3_groups[(size_t) it.g];
		double near = std::clamp((it.depth + dmax) / (2 * dmax), 0.0, 1.0);   // 0 = far, 1 = near
		QColor c = group_color(gr.color_index);
		c.setAlpha(int(110 + 120 * near));
		if (it.i < gr.symbols.size() && !gr.symbols[it.i].isEmpty())
		{
			p.setFont(sym_font);
			p.setPen(c);
			QFontMetrics sfm(sym_font);
			int tw = sfm.horizontalAdvance(gr.symbols[it.i]);
			p.drawText(QPointF(it.pt.x() - tw / 2.0, it.pt.y() + sfm.ascent() / 2.0 - 1), gr.symbols[it.i]);
			p.setFont(font);
		}
		else
		{
			double r = 2.2 + 1.3 * near;
			p.setPen(Qt::NoPen);
			p.setBrush(c);
			p.drawEllipse(it.pt, r, r);
		}
		if (m_collect_hits && it.i < gr.source_rows.size() && gr.source_rows[it.i] != INVALID_ROW)
		{
			HitTarget ht;
			ht.pos = it.pt;
			ht.source_row = gr.source_rows[it.i];
			m_hit_targets.push_back(ht);
		}
	}

	// ── Means: a large marker per group, labelled with the group's name ──
	if (m_s3_show_means)
	{
		QFont mean_font = font;
		mean_font.setBold(true);
		mean_font.setPixelSize(TITLE_SIZE);
		QFontMetrics mfm(mean_font);
		for (auto &gr : m_s3_groups)
		{
			double sum[3] = { 0, 0, 0 };
			size_t n = 0;
			size_t m = std::min({ gr.x.size(), gr.y.size(), gr.z.size() });
			for (size_t i = 0; i < m; i++)
			{
				if (!std::isfinite(gr.x[i]) || !std::isfinite(gr.y[i]) || !std::isfinite(gr.z[i])) continue;
				sum[0] += gr.x[i]; sum[1] += gr.y[i]; sum[2] += gr.z[i];
				n++;
			}
			if (n == 0) continue;
			Proj q = project(norm(0, sum[0] / n), norm(1, sum[1] / n), norm(2, sum[2] / n));
			QColor c = group_color(gr.color_index);
			p.setPen(QPen(pal().background, 1.5));
			p.setBrush(c);
			p.drawEllipse(q.pt, 6.5, 6.5);
			if (!gr.label.isEmpty())
			{
				p.setFont(mean_font);
				QPointF tq = q.pt + QPointF(9, -6);
				// A halo keeps the label readable over the points.
				QPainterPath text;
				text.addText(tq, mean_font, gr.label);
				p.setPen(QPen(pal().background, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				p.setBrush(Qt::NoBrush);
				p.drawPath(text);
				p.setPen(Qt::NoPen);
				p.setBrush(c.darker(130));
				p.drawPath(text);
				p.setFont(font);
			}
		}
	}

	// ── Legend ──
	bool any_label = false;
	for (auto &gr : m_s3_groups) if (!gr.label.isEmpty()) { any_label = true; break; }
	if (m_s3_show_legend && any_label)
	{
		int swatch = 10, spacing = 4, padding = 6;
		int line_h = std::max(fm.height(), swatch) + 2;
		int max_lbl = 0;
		for (auto &gr : m_s3_groups) max_lbl = std::max(max_lbl, fm.horizontalAdvance(gr.label));
		int legend_w = padding + swatch + spacing + max_lbl + padding;
		int legend_h = padding + (int) m_s3_groups.size() * line_h + padding;
		int lx = left + pw - legend_w, ly = top + 4;
		QColor bg = pal().background;
		bg.setAlpha(225);
		p.setPen(QPen(pal().grid, 1));
		p.setBrush(bg);
		p.drawRoundedRect(QRectF(lx, ly, legend_w, legend_h), 3, 3);
		for (size_t i = 0; i < m_s3_groups.size(); i++)
		{
			QColor c = group_color(m_s3_groups[i].color_index);
			int ey = ly + padding + int(i) * line_h;
			p.setPen(Qt::NoPen);
			p.setBrush(c);
			p.drawEllipse(QRectF(lx + padding, ey + (line_h - swatch) / 2.0, swatch, swatch));
			p.setPen(pal().axis);
			p.drawText(lx + padding + swatch + spacing, ey + (line_h + fm.ascent() - fm.descent()) / 2,
			           m_s3_groups[i].label);
		}
	}

	// How to rotate (on screen only, not in exported figures).
	if (m_collect_hits)
	{
		QFont hint_font = font;
		hint_font.setPixelSize(SMALL_SIZE);
		hint_font.setItalic(true);
		p.setFont(hint_font);
		p.setPen(pal().muted);
		p.drawText(left, top + ph + MARGIN_BOTTOM - 6, tr("Drag to rotate · double-click to reset the view"));
		p.setFont(font);
	}
}

void PlotWidget::setHistogramBars(bool show)
{
	if (m_hist_bars == show) return;
	m_hist_bars = show;
	m_cache_valid = false;
	update();
}

void PlotWidget::setLoess(bool on, double span)
{
	if (m_loess_on == on && m_loess_span == span) return;
	bool refit = (m_loess_span != span);
	m_loess_on = on;
	m_loess_span = span;
	if (refit)
	{
		// A new span: every fit is computed again when drawn.
		m_loess_single_done = false;
		for (auto &gd : m_group_data) gd.loess_done = false;
		for (auto &cell : m_facet_cells)
		{
			cell.loess_done = false;
			for (auto &gd : cell.group_data) gd.loess_done = false;
		}
	}
	m_cache_valid = false;
	update();
}

const eda::LoessCurve &PlotWidget::loessOf(const std::vector<double> &xs, const std::vector<double> &ys,
                                           eda::LoessCurve &curve, bool &done) const
{
	if (!done)
	{
		eda::LoessOptions opt;
		opt.span = m_loess_span;
		curve = eda::loess(xs, ys, opt);
		done = true;
	}
	return curve;
}

void PlotWidget::drawLoess(QPainter &p, const eda::LoessCurve &curve, QColor color,
                           const std::function<double(double)> &toX, const std::function<double(double)> &toY) const
{
	if (!curve.valid || curve.x.size() < 2) return;
	QPolygonF band, line;
	for (size_t i = 0; i < curve.x.size(); i++)
	{
		band << QPointF(toX(curve.x[i]), toY(curve.upper[i]));
		line << QPointF(toX(curve.x[i]), toY(curve.fit[i]));
	}
	for (size_t i = curve.x.size(); i-- > 0; )
		band << QPointF(toX(curve.x[i]), toY(curve.lower[i]));
	QColor fill = color;
	fill.setAlpha(55);
	p.setPen(Qt::NoPen);
	p.setBrush(fill);
	p.drawPolygon(band);
	QColor halo = pal().background;
	halo.setAlpha(200);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(halo, 4.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.drawPolyline(line);
	p.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.drawPolyline(line);
}

void PlotWidget::setPointsVisible(bool visible)
{
	if (m_points_visible == visible) return;
	m_points_visible = visible;
	m_cache_valid = false;
	update();
}

void PlotWidget::setPointContours(std::vector<eda::DensityRegion> regions)
{
	m_contours = std::move(regions);
	m_cache_valid = false;
	update();
}

void PlotWidget::setGroupContours(const std::function<std::vector<eda::DensityRegion>(const GroupData &)> &regions)
{
	for (auto &gd : m_group_data) gd.contours = regions(gd);
	m_cache_valid = false;
	update();
}

// The regions of a density: filled, the smaller ones over the larger ones, or as outlines with a halo that makes them
// visible over dense points.
static void draw_regions(QPainter &p, const std::vector<eda::DensityRegion> &regions, QColor color, bool filled,
                         Qt::PenStyle style, bool halo, const Axis &toX, const Axis &toY)
{
	for (auto &region : regions)
	{
		QPainterPath path;   // with holes, if any
		for (auto &line : region.lines)
		{
			if (line.x.size() < 2) continue;
			path.moveTo(toX(line.x[0]), toY(line.y[0]));
			for (size_t i = 1; i < line.x.size(); i++) path.lineTo(toX(line.x[i]), toY(line.y[i]));
			if (line.closed) path.closeSubpath();
		}
		if (filled)
		{
			color.setAlpha(36);
			p.setPen(Qt::NoPen);
			p.setBrush(color);
			p.drawPath(path);
			continue;
		}
		p.setBrush(Qt::NoBrush);
		if (halo)
		{
			QColor background = pal().background;
			background.setAlpha(190);
			p.setPen(QPen(background, 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawPath(path);
		}
		p.setPen(QPen(color, 1.7, style, Qt::FlatCap, Qt::RoundJoin));
		p.drawPath(path);
	}
}

void PlotWidget::setGuideLines(std::vector<GuideLine> lines)
{
	m_guide_lines = std::move(lines);
	m_cache_valid = false;
	update();
}

void PlotWidget::setBoxOverlays(bool points, bool violins)
{
	if (m_box_points == points && m_box_violins == violins) return;
	m_box_points = points;
	m_box_violins = violins;
	m_cache_valid = false;
	update();
}

void PlotWidget::setHistogramData(std::vector<double> values,
                                   const QString &x_label, const QString &y_label,
                                   const QString &title, int nbins)
{
	m_mode = Mode::Histogram;
	m_bins = computeBins(values, nbins);
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_hist_group_labels.clear();
	m_show_density = false;
	m_density_curves.clear();
	m_cache_valid = false;
	update();
}

void PlotWidget::setHistogramData(std::vector<double> values, std::vector<QString> groups,
                                   const QString &x_label, const QString &y_label,
                                   const QString &title, int nbins,
                                   const std::vector<QString> &group_levels)
{
	m_mode = Mode::Histogram;

	// Build shared bin edges from the pooled value range; Sturges' rule on
	// pooled n. This is what makes the overlaid histograms directly
	// comparable across groups.
	m_bins = computeBins(values, nbins);

	// Discover unique groups: those of group_levels, then first-seen order.
	m_hist_group_labels = group_levels;
	std::map<QString, int> idx;
	for (auto &level : group_levels) idx.emplace(level, (int)idx.size());
	size_t n = std::min(values.size(), groups.size());
	for (size_t i = 0; i < n; i++) {
		if (idx.find(groups[i]) == idx.end()) {
			idx[groups[i]] = (int)m_hist_group_labels.size();
			m_hist_group_labels.push_back(groups[i]);
		}
	}
	int ng = (int)m_hist_group_labels.size();

	// Allocate per-group counters on every bin.
	for (auto &b : m_bins) {
		b.group_counts.assign(ng, 0);
	}

	// Tally per-group counts against the shared bin grid. Mirrors the
	// classification logic in computeBins (clamped to [0, nbins-1]).
	if (!m_bins.empty()) {
		double lo = m_bins.front().lo;
		double hi = m_bins.back().hi;
		int nb = (int)m_bins.size();
		double bin_width = (hi - lo) / nb;
		if (bin_width > 0)
		{
			for (size_t i = 0; i < n; i++) {
				auto it = idx.find(groups[i]);
				if (it == idx.end()) continue;
				int g = it->second;
				int bi = (int)((values[i] - lo) / bin_width);
				if (bi < 0) bi = 0;
				if (bi >= nb) bi = nb - 1;
				m_bins[bi].group_counts[g]++;
			}
		}
	}

	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_show_density = false;
	m_density_curves.clear();
	m_cache_valid = false;
	update();
}

void PlotWidget::setBarChartData(std::vector<QString> labels, std::vector<int> counts,
                                  const QString &x_label, const QString &y_label,
                                  const QString &title)
{
	m_mode = Mode::BarChart;
	m_bar_labels = std::move(labels);
	m_bar_counts = std::move(counts);
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_show_regression = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setBarChartData(std::vector<QString> labels,
                                  std::vector<QString> group_labels,
                                  std::vector<std::vector<int>> counts_by_group,
                                  const QString &x_label, const QString &y_label,
                                  const QString &title)
{
	m_mode = Mode::BarChart;
	m_bar_labels = std::move(labels);
	m_bar_group_labels = std::move(group_labels);
	m_bar_grouped_counts = std::move(counts_by_group);
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();

	// Build a fallback m_bar_counts (sum across groups) so any code path
	// that reads from m_bar_counts (e.g. legacy y-range computation when
	// m_bar_grouped_counts is empty by mistake) still has something sensible.
	// renderBarChart prefers m_bar_grouped_counts when non-empty.
	m_bar_counts.assign(m_bar_labels.size(), 0);
	for (size_t g = 0; g < m_bar_grouped_counts.size(); g++) {
		for (size_t c = 0; c < m_bar_grouped_counts[g].size() && c < m_bar_counts.size(); c++) {
			m_bar_counts[c] += m_bar_grouped_counts[g][c];
		}
	}

	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_show_regression = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setBarLayout(BarLayout layout)
{
	if (m_bar_layout == layout) return;
	m_bar_layout = layout;
	m_cache_valid = false;
	update();
}

void PlotWidget::setBarValueData(std::vector<QString> labels,
                                 std::vector<QString> group_labels,
                                 std::vector<std::vector<double>> values,
                                 std::vector<std::vector<double>> err_lo,
                                 std::vector<std::vector<double>> err_hi,
                                 const QString &x_label, const QString &y_label,
                                 const QString &title, const QString &caption)
{
	// Start from a clean state (as setSurfaceData does), then fill the bars.
	clear();
	m_mode = Mode::BarChart;
	m_bar_labels = std::move(labels);
	m_bar_group_labels = std::move(group_labels);
	m_bar_values = std::move(values);
	m_bar_err_lo = std::move(err_lo);
	m_bar_err_hi = std::move(err_hi);
	m_bar_caption = caption;
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_cache_valid = false;
	update();
}

void PlotWidget::setBarReferenceLines(std::vector<double> values)
{
	m_bar_reference_lines = std::move(values);
	m_cache_valid = false;
	update();
}

void PlotWidget::setColorScale(std::optional<ColorScale> scale)
{
	m_color_scale = std::move(scale);
	if (m_color_scale && !(m_color_scale->hi > m_color_scale->lo))
	{
		// A single value: it is in the middle of the scale.
		const double pad = (m_color_scale->lo != 0) ? std::abs(m_color_scale->lo) * 0.1 : 0.5;
		m_color_scale->lo -= pad;
		m_color_scale->hi = m_color_scale->lo + 2 * pad;
	}
	m_cache_valid = false;
	update();
}

void PlotWidget::setPointValues(std::vector<double> values)
{
	m_point_values = std::move(values);
	m_cache_valid = false;
	update();
}

void PlotWidget::setHeatmapData(std::vector<QString> x_labels,
                                 std::vector<QString> y_labels,
                                 std::vector<std::vector<double>> values,
                                 const QString &x_label, const QString &y_label,
                                 const QString &title)
{
	m_mode = Mode::Heatmap;
	m_heatmap_x_labels = std::move(x_labels);
	m_heatmap_y_labels = std::move(y_labels);
	m_heatmap_values = std::move(values);
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;

	// Wipe state from other modes — leaving stale m_group_data or m_bins
	// around is harmless (render dispatch goes by m_mode) but the clear()
	// pattern other setters follow makes detach/save paths predictable.
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_point_labels.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_line_curves.clear();
	m_eff_curves.clear();
	m_eff_level_labels.clear();
	m_eff_caption.clear();
	m_surf_x.clear();
	m_surf_y.clear();
	m_surf_panels.clear();
	m_surf_z_label.clear();
	m_surf_show_colorbar = true;
	m_ppc_points.clear();
	m_density_curves.clear();
	m_show_regression = false;
	m_show_density = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setLinePlotData(std::vector<LineCurve> curves,
                                  const QString &x_label, const QString &y_label,
                                  const QString &title)
{
	m_mode = Mode::LinePlot;
	m_line_curves = std::move(curves);
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_ppc_points.clear();
	m_show_regression = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setPpcDiscreteData(std::vector<PpcBarPoint> points,
                                     const QString &x_label, const QString &y_label,
                                     const QString &title,
                                     bool integer_x_ticks)
{
	m_mode = Mode::PpcDiscrete;
	m_ppc_points = std::move(points);
	m_ppc_integer_ticks = integer_x_ticks;
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_line_curves.clear();
	m_show_regression = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setRegressionLine(double intercept, double slope, double r2)
{
	m_show_regression = true;
	m_reg_intercept = intercept;
	m_reg_slope = slope;
	m_reg_r2 = r2;
	m_cache_valid = false;
	update();
}

void PlotWidget::clearRegressionLine()
{
	m_show_regression = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setDensityCurve(std::vector<double> curve_x, std::vector<double> curve_y)
{
	// Backward-compat single-curve overload: wrap into a 1-element vector
	// with color_index == -1 (renderer treats this as the default density
	// color).
	DensityCurve c;
	c.x = std::move(curve_x);
	c.y = std::move(curve_y);
	c.color_index = -1;
	m_density_curves.clear();
	m_density_curves.push_back(std::move(c));
	m_show_density = true;
	m_cache_valid = false;
	update();
}

void PlotWidget::setDensityCurves(std::vector<DensityCurve> curves)
{
	m_density_curves = std::move(curves);
	m_show_density = !m_density_curves.empty();
	m_cache_valid = false;
	update();
}

void PlotWidget::clearDensityCurve()
{
	m_show_density = false;
	m_density_curves.clear();
	m_cache_valid = false;
	update();
}

void PlotWidget::setFixedYTicks(std::vector<double> ticks)
{
	m_fixed_y_ticks = std::move(ticks);
	m_cache_valid = false;
	update();
}

void PlotWidget::setRidgeData(std::vector<Ridge> ridges, std::vector<QString> rows, const QString &x_label,
                              const QString &y_label, const QString &title)
{
	const auto x_scale = m_x_scale;
	clear();
	m_x_scale = x_scale;
	m_mode = Mode::Ridges;
	m_ridges = std::move(ridges);
	m_ridge_rows = std::move(rows);
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	update();
}

void PlotWidget::clearFixedYTicks()
{
	m_fixed_y_ticks.clear();
	m_cache_valid = false;
	update();
}

// ── User-controlled overrides ───────────────────────────────────────
//
// These setters configure persistent user preferences (custom axis
// ranges, custom facet layout). They live alongside the auto-fit logic;
// renderers consult them, but only after the user has explicitly set
// values. The customization dialog in analysis_view wires these to its
// form fields. setData / setHistogramData / etc. callers in non-facet
// paths invoke setForcedXRange / setForcedYRange immediately after
// loading data so the next paint honors the override.

void PlotWidget::setForcedXRange(double lo, double hi)
{
	if (!std::isfinite(lo) || !std::isfinite(hi) || hi <= lo) {
		clearForcedXRange();
		return;
	}
	m_user_xrange = std::make_pair(lo, hi);
	m_forced_xrange = m_user_xrange;
	m_cache_valid = false;
	update();
}

void PlotWidget::setForcedYRange(double lo, double hi)
{
	if (!std::isfinite(lo) || !std::isfinite(hi) || hi <= lo) {
		clearForcedYRange();
		return;
	}
	m_user_yrange = std::make_pair(lo, hi);
	m_forced_yrange = m_user_yrange;
	m_cache_valid = false;
	update();
}

void PlotWidget::clearForcedXRange()
{
	m_user_xrange.reset();
	m_forced_xrange.reset();
	m_cache_valid = false;
	update();
}

void PlotWidget::clearForcedYRange()
{
	m_user_yrange.reset();
	m_forced_yrange.reset();
	m_cache_valid = false;
	update();
}

void PlotWidget::setFacetNColsOverride(int ncols)
{
	m_facet_ncols_override = (ncols > 0) ? ncols : 0;
	m_cache_valid = false;
	update();
}

void PlotWidget::setTitle(const QString &title)
{
	if (title.isEmpty()) return;
	m_title = title;
	m_cache_valid = false;
	update();
}

void PlotWidget::setXLabel(const QString &label)
{
	if (label.isEmpty()) return;
	m_x_label = label;
	m_cache_valid = false;
	update();
}

void PlotWidget::setYLabel(const QString &label)
{
	if (label.isEmpty()) return;
	m_y_label = label;
	m_cache_valid = false;
	update();
}

void PlotWidget::setEffectsPlotData(std::vector<EffectsCurve> curves,
                                     const QString &x_label, const QString &y_label,
                                     const QString &title,
                                     const QString &caption,
                                     std::vector<QString> level_labels,
                                     bool show_ci,
                                     bool show_legend)
{
	m_mode = Mode::EffectsPlot;
	m_eff_curves = std::move(curves);
	m_eff_level_labels = std::move(level_labels);
	m_eff_caption = caption;
	m_eff_show_ci = show_ci;
	m_eff_show_legend = show_legend;
	m_eff_color_labels.clear();
	m_eff_style_labels.clear();
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;

	// Wipe any state that other modes might have left behind, so a tab
	// switch from (e.g.) GroupedScatter to EffectsPlot doesn't show stale
	// ellipses or legend entries.
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_point_labels.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_line_curves.clear();
	m_ppc_points.clear();
	m_show_regression = false;
	m_show_density = false;
	m_cache_valid = false;
	update();
}

void PlotWidget::setEffectsStyles(std::vector<QString> color_labels, std::vector<QString> style_labels)
{
	m_eff_color_labels = std::move(color_labels);
	m_eff_style_labels = std::move(style_labels);
	m_cache_valid = false;
	update();
}

void PlotWidget::setSurfaceData(std::vector<double> x, std::vector<double> y,
                                std::vector<SurfacePanel> panels,
                                const QString &x_label, const QString &y_label,
                                const QString &z_label, const QString &title,
                                const QString &caption,
                                bool show_colorbar)
{
	// Wipe the other modes' state first (as setEffectsPlotData does).
	clear();
	m_mode = Mode::Surface;
	m_surf_x = std::move(x);
	m_surf_y = std::move(y);
	m_surf_panels = std::move(panels);
	m_surf_z_label = z_label;
	m_surf_show_colorbar = show_colorbar;
	m_eff_caption = caption;
	m_x_label = x_label;
	m_y_label = y_label;
	m_title = title;
	m_cache_valid = false;
	update();
}

void PlotWidget::setAxisScales(AxisScale x, AxisScale y)
{
	m_x_scale = x;
	m_y_scale = y;
	m_cache_valid = false;
	update();
}

void PlotWidget::setFacetedData(FacetedPlot plot)
{
	m_mode = Mode::Facet;
	m_facet_cells = std::move(plot.cells);
	m_path_caption.clear();
	m_paths = false;
	for (auto &cell : m_facet_cells)
		for (auto &gd : cell.group_data)
			if (gd.hasPath()) m_paths = true;
	m_facet_inner_mode = plot.mode;
	m_facet_columns = plot.columns;
	m_facet_column_labels = std::move(plot.column_labels);
	m_facet_row_labels = std::move(plot.row_labels);
	m_facet_row_names = std::move(plot.row_names);

	m_facet_hist_group_labels.clear();
	m_facet_ridge_levels.clear();
	m_facet_box_secondary_labels.clear();
	m_facet_box_categories.clear();
	m_facet_bar_group_labels.clear();
	m_facet_color_labels.clear();
	m_facet_heatmap_x_labels.clear();
	m_facet_heatmap_y_labels.clear();
	m_facet_eff_level_labels.clear();
	m_facet_eff_curve_labels.clear();
	switch (plot.mode)
	{
	case FacetInnerMode::Histogram:
		m_facet_hist_group_labels = std::move(plot.group_labels);
		break;
	case FacetInnerMode::BoxPlot:
		m_facet_box_secondary_labels = std::move(plot.group_labels);
		m_facet_box_categories = std::move(plot.categories);
		break;
	case FacetInnerMode::BarChart:
		m_facet_bar_group_labels = std::move(plot.group_labels);
		break;
	case FacetInnerMode::GroupedScatter:
		m_facet_color_labels = std::move(plot.group_labels);
		break;
	case FacetInnerMode::Heatmap:
		m_facet_heatmap_x_labels = std::move(plot.categories);
		m_facet_heatmap_y_labels = std::move(plot.heatmap_rows);
		break;
	case FacetInnerMode::EffectsPlot:
		m_facet_eff_level_labels = std::move(plot.categories);
		m_facet_eff_curve_labels = std::move(plot.group_labels);
		break;
	case FacetInnerMode::Ridges:
		m_facet_ridge_levels = std::move(plot.group_labels);
		break;
	case FacetInnerMode::Scatter:
		break;
	}
	m_facet_separate_y = plot.separate_y;
	m_facet_style_labels = std::move(plot.style_labels);
	m_reverse_x = plot.reverse_axes;
	m_reverse_y = plot.reverse_axes;
	m_show_means = plot.show_means;
	m_show_ellipses = plot.show_ellipses;
	m_show_group_regression = plot.show_regression;
	m_x_label = plot.x_label;
	m_y_label = plot.y_label;
	m_title = plot.title;

	// Wipe per-type buffers; renderFacetGrid will swap cell data into them
	// during the inner pass.
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_point_labels.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_line_curves.clear();
	m_ppc_points.clear();
	m_show_regression = false;
	m_show_density = false;
	m_density_curves.clear();
	m_cache_valid = false;
	update();
}


void PlotWidget::showMessage(const QString &text)
{
	clear();
	m_message = text;
	m_cache_valid = false;
	update();
}

void PlotWidget::clear()
{
	m_mode = Mode::Empty;
	m_message.clear();
	m_ridges.clear();
	m_ridge_rows.clear();
	m_paths = false;
	m_path_caption.clear();
	m_guide_lines.clear();
	m_s3_groups.clear();
	m_x.clear();
	m_loess_single_done = false;
	m_contours.clear();
	m_y.clear();
	m_point_labels.clear();
	m_source_rows.clear();
	m_boxes.clear();
	m_box_secondary_labels.clear();
	m_bins.clear();
	m_hist_group_labels.clear();
	m_bar_labels.clear();
	m_bar_counts.clear();
	m_bar_grouped_counts.clear();
	m_bar_values.clear();
	m_bar_err_lo.clear();
	m_bar_err_hi.clear();
	m_bar_caption.clear();
	m_bar_reference_lines.clear();
	m_bar_group_labels.clear();
	m_heatmap_x_labels.clear();
	m_heatmap_y_labels.clear();
	m_heatmap_values.clear();
	m_point_values.clear();
	m_color_scale.reset();
	m_group_data.clear();
	m_color_labels.clear();
	m_style_labels.clear();
	m_title.clear();
	m_show_regression = false;
	m_show_density = false;
	m_show_means = false;
	m_show_ellipses = false;
	m_show_group_regression = false;
	m_use_labels = false;
	m_reverse_x = false;
	m_reverse_y = false;
	m_density_curves.clear();
	m_line_curves.clear();
	m_eff_curves.clear();
	m_eff_level_labels.clear();
	m_eff_caption.clear();
	m_ppc_points.clear();
	m_ppc_integer_ticks = false;
	m_fixed_y_ticks.clear();
	m_facet_cells.clear();
	m_facet_hist_group_labels.clear();
	m_facet_ridge_levels.clear();
	m_facet_box_secondary_labels.clear();
	m_facet_box_categories.clear();
	m_facet_bar_group_labels.clear();
	m_facet_color_labels.clear();
	m_facet_style_labels.clear();
	m_facet_heatmap_x_labels.clear();
	m_facet_heatmap_y_labels.clear();
	m_facet_eff_level_labels.clear();
	m_facet_eff_curve_labels.clear();
	m_facet_columns = 0;
	m_facet_column_labels.clear();
	m_facet_row_labels.clear();
	m_facet_row_names.clear();
	m_x_scale = m_y_scale = AxisScale::Linear;
	m_facet_render_active = false;
	m_facet_panel_title.clear();
	m_forced_xrange.reset();
	m_forced_yrange.reset();
	m_cache_valid = false;
	m_hit_targets.clear();
	update();
}

bool PlotWidget::hasData() const
{
	return m_mode != Mode::Empty;
}


// ── Statistics ──────────────────────────────────────────────────────

double PlotWidget::quantile_sorted(const std::vector<double> &sorted, double p)
{
	if (sorted.empty()) return 0;
	double index = p * (sorted.size() - 1);
	size_t lo = (size_t)std::floor(index);
	size_t hi = (size_t)std::ceil(index);
	if (lo == hi || hi >= sorted.size()) return sorted[lo];
	double frac = index - lo;
	return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

std::vector<PlotWidget::BoxStats> PlotWidget::computeBoxStats(
	const std::vector<QString> &groups, const std::vector<double> &values,
	const std::vector<intptr_t> &source_rows,
	const std::vector<QString> &style_groups,
	const std::vector<QString> &secondary_levels)
{
	bool has_rows = !source_rows.empty();
	bool has_secondary = !style_groups.empty();

	// (value, source_row) pairs let us keep the row association across the
	// per-group sort that whisker/outlier extraction needs. INVALID_ROW is
	// used as a fill value when the caller didn't supply rows or when a
	// point's index runs past source_rows.size().
	using Pair = std::pair<double, intptr_t>;

	// Composite key when secondary grouping is active: "primary\x1Fsecondary"
	// (0x1F is the ASCII unit separator — same trick as the grouped-scatter
	// composite key in buildGroups). Order is preserved as first-seen.
	struct CellKey {
		QString primary;
		QString secondary;
		QString composite;  // for map lookup; primary alone when no secondary
		bool operator<(const CellKey &o) const { return composite < o.composite; }
	};

	std::vector<CellKey> order;
	std::map<QString, std::vector<Pair>> grouped;

	// Track secondary-level → palette index in first-seen order. The same
	// secondary level always gets the same color across all primaries, and
	// across the panels of a faceted plot (secondary_levels).
	std::map<QString, int> secondary_idx;
	for (auto &level : secondary_levels)
		secondary_idx.emplace(level, (int)secondary_idx.size());

	size_t n = std::min(groups.size(), values.size());
	if (has_secondary) n = std::min(n, style_groups.size());

	for (size_t i = 0; i < n; i++)
	{
		QString primary = groups[i];
		QString secondary = has_secondary ? style_groups[i] : QString();
		QString composite = has_secondary
			? (primary + QChar(0x1F) + secondary)
			: primary;

		if (grouped.find(composite) == grouped.end()) {
			CellKey ck;
			ck.primary = primary;
			ck.secondary = secondary;
			ck.composite = composite;
			order.push_back(ck);
		}
		if (has_secondary && secondary_idx.find(secondary) == secondary_idx.end()) {
			secondary_idx[secondary] = (int)secondary_idx.size();
		}
		intptr_t row = (has_rows && i < source_rows.size()) ? source_rows[i] : INVALID_ROW;
		grouped[composite].push_back({values[i], row});
	}

	std::vector<BoxStats> result;
	for (auto &ck : order)
	{
		auto &pairs = grouped[ck.composite];
		if (pairs.empty()) continue;

		std::sort(pairs.begin(), pairs.end(),
		          [](const Pair &a, const Pair &b) { return a.first < b.first; });

		// Build a value-only view for the existing whisker / quantile logic.
		std::vector<double> vals;
		vals.reserve(pairs.size());
		for (auto &p : pairs) vals.push_back(p.first);

		BoxStats bs;
		bs.label = ck.composite;          // display fallback; renderer uses
		                                  // primary_label for cluster axis ticks
		bs.primary_label = ck.primary;
		bs.secondary_label = ck.secondary;
		bs.secondary_index = has_secondary ? secondary_idx[ck.secondary] : -1;
		double sum = 0;
		for (double v : vals) sum += v;
		bs.mean = sum / vals.size();
		bs.median = quantile_sorted(vals, 0.5);
		bs.q1 = quantile_sorted(vals, 0.25);
		bs.q3 = quantile_sorted(vals, 0.75);

		double iqr = bs.q3 - bs.q1;
		double fence_lo = bs.q1 - 1.5 * iqr;
		double fence_hi = bs.q3 + 1.5 * iqr;

		// Whiskers extend to the most extreme data point within the fences.
		bs.whisker_lo = bs.q1;
		bs.whisker_hi = bs.q3;
		for (double v : vals)
		{
			if (v >= fence_lo) {
				bs.whisker_lo = v;
				break;
			}
		}
		for (auto it = vals.rbegin(); it != vals.rend(); ++it)
		{
			if (*it <= fence_hi) {
				bs.whisker_hi = *it;
				break;
			}
		}

		// Outliers — keep the source-row association so click-to-source can
		// dispatch correctly when the user clicks an outlier dot.
		for (auto &pair : pairs)
		{
			if (pair.first < fence_lo || pair.first > fence_hi) {
				bs.outliers.push_back(pair.first);
				bs.outlier_rows.push_back(pair.second);
			}
		}

		// All the values, for the points and violin overlays.
		bs.values = std::move(vals);
		bs.rows.reserve(pairs.size());
		for (auto &pair : pairs) bs.rows.push_back(pair.second);

		result.push_back(std::move(bs));
	}

	return result;
}

std::vector<PlotWidget::HistBin> PlotWidget::computeBins(const std::vector<double> &values, int nbins)
{
	if (values.empty()) return {};

	double lo = *std::min_element(values.begin(), values.end());
	double hi = *std::max_element(values.begin(), values.end());

	if (hi - lo < 1e-10) {
		lo -= 0.5;
		hi += 0.5;
	}

	// Sturges' rule if not specified
	if (nbins <= 0)
		nbins = std::max(5, (int)std::ceil(std::log2(values.size()) + 1));
	double bin_width = (hi - lo) / nbins;

	std::vector<HistBin> bins(nbins);
	for (int i = 0; i < nbins; i++)
	{
		bins[i].lo = lo + i * bin_width;
		bins[i].hi = lo + (i + 1) * bin_width;
		bins[i].count = 0;
	}

	for (double v : values)
	{
		int idx = (int)((v - lo) / bin_width);
		if (idx < 0) idx = 0;
		if (idx >= nbins) idx = nbins - 1;
		bins[idx].count++;
	}

	return bins;
}

std::vector<PlotWidget::HistBin> PlotWidget::computeGroupedBins(
	const std::vector<double> &values,
	const std::vector<QString> &groups,
	std::vector<QString> &group_labels_out,
	int nbins,
	const std::vector<QString> &group_levels)
{
	// Same bin edges as the ungrouped case: based on the pooled value range.
	// This is what makes the overlay panels directly comparable.
	auto bins = computeBins(values, nbins);
	if (bins.empty()) {
		group_labels_out.clear();
		return bins;
	}

	// Discover unique groups in first-seen order, and assign each value its
	// group index. We DO NOT zero `count`: callers may consume either the
	// total or the per-group breakdown.
	group_labels_out = group_levels;
	std::map<QString, int> idx_map;
	for (auto &level : group_levels) idx_map.emplace(level, (int)idx_map.size());
	size_t n = std::min(values.size(), groups.size());

	for (size_t i = 0; i < n; i++) {
		if (idx_map.find(groups[i]) == idx_map.end()) {
			idx_map[groups[i]] = (int)group_labels_out.size();
			group_labels_out.push_back(groups[i]);
		}
	}
	int ng = (int)group_labels_out.size();

	for (auto &b : bins) {
		b.group_counts.assign(ng, 0);
	}

	double lo = bins.front().lo;
	double hi = bins.back().hi;
	int nb = (int)bins.size();
	double bin_width = (hi - lo) / nb;
	if (bin_width <= 0) return bins;

	for (size_t i = 0; i < n; i++) {
		auto it = idx_map.find(groups[i]);
		if (it == idx_map.end()) continue;
		int g = it->second;
		int bi = (int)((values[i] - lo) / bin_width);
		if (bi < 0) bi = 0;
		if (bi >= nb) bi = nb - 1;
		bins[bi].group_counts[g]++;
	}

	return bins;
}


// ── Grouped scatter helpers ─────────────────────────────────────────

std::vector<PlotWidget::GroupData> PlotWidget::buildGroups(
	const std::vector<QString> &labels,
	const std::vector<double> &x,
	const std::vector<double> &y,
	double chi2_scale,
	const std::vector<QString> &point_labels,
	const std::vector<QString> &style_groups,
	const std::vector<intptr_t> &source_rows,
	const std::vector<QString> &color_levels,
	const std::vector<QString> &style_levels)
{
	bool has_source_rows = !source_rows.empty();

	// Partition points into groups, preserving first-seen order.
	std::vector<QString> order;
	std::map<QString, size_t> index_map;

	// Palette slots of the base groups and marker shapes of the style levels: those of the given levels, then
	// first-seen order.
	bool has_style = !style_groups.empty();
	auto index_of = [](std::map<QString, int> &indices, const QString &level) {
		return indices.emplace(level, (int)indices.size()).first->second;
	};
	std::map<QString, int> base_index_map, style_index_map;
	for (auto &level : color_levels) index_of(base_index_map, level);
	for (auto &level : style_levels) index_of(style_index_map, level);

	std::vector<GroupData> groups;

	bool has_labels = !point_labels.empty();
	size_t n = std::min({labels.size(), x.size(), y.size()});
	for (size_t i = 0; i < n; i++)
	{
		// Build the composite group key.
		QString key;
		if (has_style && i < style_groups.size()) {
			key = labels[i] + QChar(0x1F) + style_groups[i];
		} else {
			key = labels[i];
		}

		auto it = index_map.find(key);
		size_t gi;
		if (it == index_map.end()) {
			gi = groups.size();
			index_map[key] = gi;
			groups.emplace_back();
			groups.back().label = key;

			groups.back().color_index = index_of(base_index_map, labels[i]);
			if (has_style && i < style_groups.size())
				groups.back().style_index = index_of(style_index_map, style_groups[i]);
		} else {
			gi = it->second;
		}
		groups[gi].x.push_back(x[i]);
		groups[gi].y.push_back(y[i]);
		if (has_labels && i < point_labels.size())
			groups[gi].symbols.push_back(point_labels[i]);
		if (has_source_rows) {
			intptr_t row = (i < source_rows.size()) ? source_rows[i] : INVALID_ROW;
			groups[gi].source_rows.push_back(row);
		}
	}

	// Compute per-group statistics: mean, OLS regression, and (n≥3) covariance → ellipse.
	for (auto &gd : groups)
	{
		size_t gn = gd.x.size();
		if (gn == 0) continue;

		// Mean
		double sx = 0, sy = 0;
		for (size_t i = 0; i < gn; i++) { sx += gd.x[i]; sy += gd.y[i]; }
		gd.mean_x = sx / gn;
		gd.mean_y = sy / gn;

		if (gn < 2) {
			gd.ellipse_valid = false;
			gd.reg_valid = false;
			continue;
		}

		// Sums of squared deviations — used by both the ellipse (after
		// dividing by n−1 to get the sample covariance) and the regression
		// (slope = sxy/sxx; R² = sxy²/(sxx·syy)). Computed once, used twice.
		double sxx = 0, syy = 0, sxy = 0;
		for (size_t i = 0; i < gn; i++) {
			double dx = gd.x[i] - gd.mean_x;
			double dy = gd.y[i] - gd.mean_y;
			sxx += dx * dx;
			syy += dy * dy;
			sxy += dx * dy;
		}

		// ── Regression. Valid whenever there is non-zero variation in x
		// (otherwise the slope is undefined). When y is constant, R² is 0
		// by convention rather than 0/0.
		const bool x_varies = varies(sxx, gd.mean_x, gn), y_varies = varies(syy, gd.mean_y, gn);
		if (x_varies) {
			gd.reg_slope = sxy / sxx;
			gd.reg_intercept = gd.mean_y - gd.reg_slope * gd.mean_x;
			gd.reg_r2 = y_varies ? (sxy * sxy) / (sxx * syy) : 0.0;
			gd.reg_valid = true;
		} else {
			gd.reg_valid = false;
		}

		// ── Ellipse. Needs at least 3 points and a non-degenerate covariance.
		if (gn < 3) {
			gd.ellipse_valid = false;
			continue;
		}

		double cxx = sxx / (gn - 1);
		double cyy = syy / (gn - 1);
		double cxy = sxy / (gn - 1);

		if (!x_varies && !y_varies) {
			gd.ellipse_valid = false;
			continue;
		}

		// Eigenvalues of 2×2 symmetric matrix [[cxx, cxy], [cxy, cyy]]. The smaller one from their product, the
		// determinant: as trace / 2 - sqrt(disc), it is lost to rounding when the two variables have very different
		// units (audit N9). It is 0 (the ellipse is a segment) for collinear points.
		double det = std::max(cxx * cyy - cxy * cxy, 0.0);
		double lambda1 = 0.5 * (cxx + cyy) + std::hypot(0.5 * (cxx - cyy), cxy);
		double lambda2 = det / lambda1;

		// Rotation angle of the principal axis.
		gd.ellipse_angle = 0.5 * std::atan2(2.0 * cxy, cxx - cyy);

		// Semi-axes scaled by the chi-squared quantile for the desired confidence level.
		gd.ellipse_a = std::sqrt(lambda1 * chi2_scale);
		gd.ellipse_b = std::sqrt(lambda2 * chi2_scale);
		gd.ellipse_valid = true;
	}

	return groups;
}


// ── Rendering ───────────────────────────────────────────────────────

void PlotWidget::setTextStyle(const QString &family, double size)
{
	const double scale = size > 0 ? size / TEXT_SIZE : 1;
	if (m_font_family == family && m_scale == scale) return;
	m_font_family = family;
	m_scale = scale;
	m_cache_valid = false;
	update();
}

void PlotWidget::renderPlot(QPainter &p, int w, int h)
{
	if (m_scale == 1)
	{
		renderLayout(p, w, h);
		return;
	}
	// The layout is that of a larger or smaller plot, so that every part of it keeps its proportion to the text.
	p.fillRect(0, 0, w, h, pal().background);
	p.save();
	p.scale(m_scale, m_scale);
	renderLayout(p, int(w / m_scale), int(h / m_scale));
	p.restore();
}

int PlotWidget::letterWidth() const
{
	return m_letter.isEmpty() ? 0 : QFontMetrics(plot_font(TITLE_SIZE, true)).horizontalAdvance(m_letter) + 6;
}

void PlotWidget::renderLayout(QPainter &p, int w, int h)
{
	int pw = w - MARGIN_LEFT - MARGIN_RIGHT;
	int ph = h - MARGIN_TOP - MARGIN_BOTTOM;
	if (pw <= 0 || ph <= 0) return;

	int left   = MARGIN_LEFT;
	int top    = MARGIN_TOP;

	p.setRenderHint(QPainter::Antialiasing);
	p.fillRect(0, 0, w, h, pal().background);
	if (!s_place.isNull()) p.setClipRect(s_place);

	// The color bar has a strip of its own, unless there is no room for it.
	m_color_bar_space = 0;
	m_color_bar_bottom = (m_mode == Mode::Heatmap || (m_mode == Mode::Facet && m_facet_inner_mode == FacetInnerMode::Heatmap))
	                     ? 0 : top + ph;   // a heatmap has its labels under its frame (see renderHeatmap)
	if (m_color_scale)
	{
		QFont font = plot_font(TEXT_SIZE);
		const int space = colorBarSpace(QFontMetrics(font));
		if (pw - space >= 60) m_color_bar_space = space;
		pw -= m_color_bar_space;
	}

	switch (m_mode)
	{
	case Mode::Scatter:        renderScatter(p, left, top, pw, ph, 0, 0, 0, 0); break;
	case Mode::GroupedScatter: renderGroupedScatter(p, left, top, pw, ph); break;
	case Mode::BoxPlot:        renderBoxPlot(p, left, top, pw, ph); break;
	case Mode::Histogram:      renderHistogram(p, left, top, pw, ph); break;
	case Mode::Ridges:         renderRidges(p, left, top, pw, ph); break;
	case Mode::BarChart:       renderBarChart(p, left, top, pw, ph); break;
	case Mode::Heatmap:        renderHeatmap(p, left, top, pw, ph); break;
	case Mode::LinePlot:       renderLinePlot(p, left, top, pw, ph); break;
	case Mode::PpcDiscrete:    renderPpcDiscrete(p, left, top, pw, ph); break;
	case Mode::EffectsPlot:    renderEffectsPlot(p, left, top, pw, ph); break;
	case Mode::Surface:        renderSurface(p, left, top, pw, ph); break;
	case Mode::Facet:          renderFacetGrid(p, left, top, pw, ph); break;
	case Mode::Scatter3D:      renderScatter3D(p, left, top, pw, ph); break;
	default: break;
	}

	if (!m_letter.isEmpty())
	{
		// On the line of the title.
		p.setFont(plot_font(TITLE_SIZE, true));
		p.setPen(QPen(pal().axis, 1));
		p.drawText(4, top - 4, m_letter);
	}

	if (m_color_bar_space > 0 && m_color_bar_bottom > top)
	{
		// At the height of the frames of the panels, under their titles.
		const int header = (m_mode == Mode::Facet) ? FACET_HEADER_HEIGHT : 0;
		renderColorBar(p, left + pw + COLOR_BAR_GAP, top + header, m_color_bar_bottom - top - header);
	}
}


// ── Color scale ─────────────────────────────────────────────────────

QColor PlotWidget::scaleColor(double value) const
{
	const auto &scale = *m_color_scale;
	const double t = std::clamp((value - scale.lo) / (scale.hi - scale.lo), 0.0, 1.0);
	if (!scale.from_zero) return continuous_color(t);
	if (value <= 0) return pal().background;
	// The smallest amount is still visible.
	return mix_colors(pal().background, pal().groups[0], 0.10 + 0.90 * t);
}

QString PlotWidget::scaleText(double value, int decimals) const
{
	switch (m_color_scale->kind)
	{
	case ColorScale::Kind::Count:
		return QString::number(std::llround(value));
	case ColorScale::Kind::Percent:
		return QString::number(value, 'f', decimals) + QLatin1Char('%');
	case ColorScale::Kind::Number:
		break;
	}
	// Very small or very large numbers.
	const double size = std::max(std::abs(m_color_scale->lo), std::abs(m_color_scale->hi));
	if (decimals > 5 || size >= 1e6) return QString::number(value, 'g', 3);
	return QString::number(value, 'f', decimals);
}

// The ticks of a color bar, and their labels.
static std::vector<std::pair<double, QString>> scale_ticks(const PlotWidget::ColorScale &scale)
{
	using Kind = PlotWidget::ColorScale::Kind;
	double tick = niceTick(scale.hi - scale.lo);
	if (scale.kind == Kind::Count) tick = std::max(tick, 1.0);
	std::vector<std::pair<double, QString>> ticks;
	const auto first = std::llround(std::ceil(scale.lo / tick - 1e-9)), last = std::llround(std::floor(scale.hi / tick + 1e-9));
	for (auto i = first; i <= last; i++)
	{
		const double v = double(i) * tick;
		ticks.emplace_back(v, tickNumber(v, tick) + (scale.kind == Kind::Percent ? QStringLiteral("%") : QString()));
	}
	return ticks;
}

int PlotWidget::colorBarSpace(const QFontMetrics &fm) const
{
	int label_width = 0;
	for (auto &[v, label] : scale_ticks(*m_color_scale)) label_width = std::max(label_width, fm.horizontalAdvance(label));
	return COLOR_BAR_GAP + COLOR_BAR_WIDTH + 5 + label_width + (m_color_scale->label.isEmpty() ? 0 : 4 + fm.height()) - 8;
}

void PlotWidget::renderColorBar(QPainter &p, int left, int top, int height)
{
	if (height < 30) return;
	const auto &scale = *m_color_scale;
	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	std::vector<std::pair<double, QString>> labels = scale_ticks(scale);
	draw_color_bar(p, QRect(left, top, COLOR_BAR_WIDTH, height),
	               [&](double t) { return scaleColor(scale.lo + t * (scale.hi - scale.lo)); });
	int label_width = 0;
	LabelRow row;
	for (auto &[v, label] : labels)
	{
		const double y = top + height - (v - scale.lo) / (scale.hi - scale.lo) * height;
		p.drawLine(QPointF(left + COLOR_BAR_WIDTH, y), QPointF(left + COLOR_BAR_WIDTH + 3, y));
		if (row.placeY(y)) p.drawText(QPointF(left + COLOR_BAR_WIDTH + 5, y + fm.ascent() / 2 - 1), label);
		label_width = std::max(label_width, fm.horizontalAdvance(label));
	}
	if (scale.label.isEmpty()) return;
	p.save();
	p.translate(left + COLOR_BAR_WIDTH + 5 + label_width + 4 + fm.ascent(), top + height / 2);
	p.rotate(-90);
	const QString label = fm.elidedText(scale.label, Qt::ElideRight, height);
	p.drawText(-fm.horizontalAdvance(label) / 2, 0, label);
	p.restore();
}

void PlotWidget::renderScatter(QPainter &p, int left, int top, int pw, int ph,
                                double, double, double, double)
{
	int bottom = top + ph;
	int right  = left + pw;

	double xlo, xhi, ylo, yhi;
	if (m_contours.empty())
	{
		axis_range(m_x, xlo, xhi);
		axis_range(m_y, ylo, yhi);
	}
	else
	{
		double x1 = 1e300, x2 = -1e300, y1 = 1e300, y2 = -1e300;
		eda::extend_range(m_contours, x1, x2, y1, y2);
		std::vector<double> xs = m_x, ys = m_y;
		xs.insert(xs.end(), { x1, x2 });
		ys.insert(ys.end(), { y1, y2 });
		axis_range(xs, xlo, xhi);
		axis_range(ys, ylo, yhi);
	}

	m_references.cover(true, xlo, xhi);
	m_references.cover(false, ylo, yhi);
	if (m_forced_xrange.has_value()) {
		xlo = m_forced_xrange->first;
		xhi = m_forced_xrange->second;
	}
	if (m_forced_yrange.has_value()) {
		ylo = m_forced_yrange->first;
		yhi = m_forced_yrange->second;
	}

	if (m_ref_line == RefLine::Diagonal)
	{
		double lo = std::min(xlo, ylo);
		double hi = std::max(xhi, yhi);
		xlo = ylo = lo;
		xhi = yhi = hi;
	}

	const Axis dataToX = Axis::across(xlo, xhi, left, pw, m_reverse_x, m_x_scale);
	Axis dataToY = Axis::up(ylo, yhi, top, ph, m_reverse_y, m_y_scale);
	dataToY.fixed_ticks = m_fixed_y_ticks;

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	draw_x_axis(p, fm, dataToX, left, top, pw, ph, m_x_tick_labels);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph, m_y_tick_labels);
	draw_y_name(p, fm, m_y_label, top, ph);

	// Title
	renderTitle(p, left, pw, top);

	// Reference line
	clip_to(p, QRect(left, top, pw, ph));
	if (m_ref_line == RefLine::HorizontalAtZero)
	{
		double y = dataToY(0);
		p.setPen(QPen(pal().refline, 1.5, Qt::DashLine));
		p.drawLine(QPointF(left, y), QPointF(right, y));
	}
	else if (m_ref_line == RefLine::HorizontalAtHalf)
	{
		double y = dataToY(0.5);
		p.setPen(QPen(pal().refline, 1.5, Qt::DashLine));
		p.drawLine(QPointF(left, y), QPointF(right, y));
	}
	else if (m_ref_line == RefLine::Diagonal)
	{
		double lo = std::max(xlo, ylo);
		double hi = std::min(xhi, yhi);
		p.setPen(QPen(pal().refline, 1.5, Qt::DashLine));
		p.drawLine(QPointF(dataToX(lo), dataToY(lo)), QPointF(dataToX(hi), dataToY(hi)));
	}

	// Regression line overlay
	if (m_show_regression)
	{
		// Compute line endpoints at the x-axis limits
		double y_at_xlo = m_reg_intercept + m_reg_slope * xlo;
		double y_at_xhi = m_reg_intercept + m_reg_slope * xhi;
		p.setPen(QPen(pal().regline, 1.8));
		p.drawLine(QPointF(dataToX(xlo), dataToY(y_at_xlo)),
		           QPointF(dataToX(xhi), dataToY(y_at_xhi)));

		// R² annotation in the top-right corner of the plot area
		QFont ann_font = plot_font(TEXT_SIZE);
		ann_font.setItalic(true);
		p.setFont(ann_font);
		p.setPen(pal().regline);
		QString r2_text = QStringLiteral("R\u00B2 = %1").arg(m_reg_r2, 0, 'f', 4);
		QFontMetrics afm(ann_font);
		int tw = afm.horizontalAdvance(r2_text);
		p.drawText(left + pw - tw - 6, top + afm.ascent() + 4, r2_text);

		// Restore base font
		QFont base_font = plot_font(TEXT_SIZE);
		p.setFont(base_font);
	}

	// The density contours have the neutral color of the axes if the colors are those of a scale.
	const QColor contour_color = hasContinuousColors() ? pal().axis : pal().density;
	draw_regions(p, m_contours, contour_color, true, Qt::SolidLine, false, dataToX, dataToY);

	// Points
	bool track_hits = m_collect_hits && !m_source_rows.empty();
	size_t n = m_points_visible ? std::min(m_x.size(), m_y.size()) : 0;
	const bool scaled = m_color_scale && m_point_values.size() == m_x.size();
	if (track_hits)
		m_hit_targets.reserve(m_hit_targets.size() + n);

	if (m_use_labels && !m_point_labels.empty())
	{
		QFont label_font = plot_font(SMALL_SIZE);
		label_font.setBold(true);
		p.setFont(label_font);
		QFontMetrics lfm(label_font);
		p.setPen(pal().point);
		p.setBrush(Qt::NoBrush);
		for (size_t i = 0; i < n; i++) {
			double x = dataToX(m_x[i]);
			double y = dataToY(m_y[i]);
			if (scaled) p.setPen(scaleColor(m_point_values[i]));
			const auto &sym = (i < m_point_labels.size()) ? m_point_labels[i] : QString();
			int tw = lfm.horizontalAdvance(sym);
			p.drawText(int(x) - tw / 2, int(y) + lfm.ascent() / 2, sym);
			if (track_hits && i < m_source_rows.size()
			    && m_source_rows[i] != INVALID_ROW) {
				HitTarget ht;
				ht.pos = QPointF(x, y);
				ht.source_row = m_source_rows[i];
				m_hit_targets.push_back(ht);
			}
		}
	}
	else
	{
		p.setPen(Qt::NoPen);
		p.setBrush(pal().point);
		if (scaled)
		{
			// A thin outline, so that the ends of the scale stand out from the background.
			QColor outline = pal().axis;
			outline.setAlpha(110);
			p.setPen(QPen(outline, 0.6));
		}
		for (size_t i = 0; i < n; i++) {
			double x = dataToX(m_x[i]);
			double y = dataToY(m_y[i]);
			if (scaled) {
				QColor color = scaleColor(m_point_values[i]);
				color.setAlpha(225);
				p.setBrush(color);
			}
			p.drawEllipse(QPointF(x, y), POINT_RADIUS, POINT_RADIUS);
			if (track_hits && i < m_source_rows.size()
			    && m_source_rows[i] != INVALID_ROW) {
				HitTarget ht;
				ht.pos = QPointF(x, y);
				ht.source_row = m_source_rows[i];
				m_hit_targets.push_back(ht);
			}
		}
	}
	draw_regions(p, m_contours, contour_color, false, Qt::SolidLine, m_points_visible, dataToX, dataToY);
	// LOESS smoother, over the points.
	if (m_loess_on)
		drawLoess(p, loessOf(m_x, m_y, m_loess_single, m_loess_single_done), pal().regline, dataToX, dataToY);
	// Guide lines: horizontal references (dashed, thin, in the colour of the reference line), then polylines over
	// the points in the colour of the axes, with a halo, so that they stay visible over dense points.
	for (const auto &g : m_guide_lines)
	{
		if (!g.x.empty() || g.y.size() != 1) continue;
		double y = dataToY(g.y[0]);
		p.setPen(QPen(pal().refline, 1.5, Qt::DashLine));
		p.drawLine(QPointF(left, y), QPointF(right, y));
	}
	for (const auto &g : m_guide_lines)
	{
		if (g.x.size() < 2 || g.x.size() != g.y.size()) continue;
		QPolygonF line;
		for (size_t i = 0; i < g.x.size(); i++)
			line << QPointF(dataToX(g.x[i]), dataToY(g.y[i]));
		const double w = g.emphasis ? 2.6 : 1.8;
		QColor halo = pal().background;
		halo.setAlpha(200);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(halo, w + 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.drawPolyline(line);
		p.setPen(QPen(pal().axis, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.drawPolyline(line);
	}
	drawReferences(p, &dataToX, &dataToY, left, top, pw, ph);
	unclip(p);
}


// ── Grouped scatter rendering ───────────────────────────────────────

void PlotWidget::renderGroupedScatter(QPainter &p, int left, int top, int pw, int ph)
{
	// The panel of a faceted plot without any data has its axes.
	const bool limits_known = m_facet_render_active && m_forced_xrange && m_forced_yrange;
	if (m_group_data.empty() && !limits_known) return;

	int bottom = top + ph;

	bool styled = !m_style_labels.empty();

	// Compute global axis ranges from all group data.
	double xlo = 1e30, xhi = -1e30, ylo = 1e30, yhi = -1e30;
	for (auto &gd : m_group_data) {
		for (double v : gd.x) { xlo = std::min(xlo, v); xhi = std::max(xhi, v); }
		for (double v : gd.y) { ylo = std::min(ylo, v); yhi = std::max(yhi, v); }
		if (m_paths) gd.extendRange(m_show_ellipses, xlo, xhi, ylo, yhi);
		eda::extend_range(gd.contours, xlo, xhi, ylo, yhi);
	}
	// Pad the ellipses into the axis range if they would extend beyond data bounds.
	if (m_show_ellipses && !m_paths)
	{
		for (auto &gd : m_group_data) {
			if (!gd.ellipse_valid) continue;
			// Conservative bound: semi-axis a is the largest possible extent.
			double extent = std::max(gd.ellipse_a, gd.ellipse_b);
			xlo = std::min(xlo, gd.mean_x - extent);
			xhi = std::max(xhi, gd.mean_x + extent);
			ylo = std::min(ylo, gd.mean_y - extent);
			yhi = std::max(yhi, gd.mean_y + extent);
		}
	}

	double xrange = xhi - xlo;
	double yrange = yhi - ylo;
	if (xrange < 1e-10) xrange = 1.0;
	if (yrange < 1e-10) yrange = 1.0;
	double xpad = xrange * 0.06;
	double ypad = yrange * 0.06;
	if (m_paths)
	{
		// Room for the names around the arrows, whatever the size of the figure, and for the caption.
		xpad = xrange * std::clamp(26.0 / std::max(pw - 52, 1), 0.06, 0.25);
		ypad = yrange * std::clamp(26.0 / std::max(ph - 52, 1), 0.06, 0.25);
	}
	xlo -= xpad; xhi += xpad;
	ylo -= ypad; yhi += ypad;
	m_references.cover(true, xlo, xhi);
	m_references.cover(false, ylo, yhi);
	if (m_forced_xrange.has_value()) {
		xlo = m_forced_xrange->first;
		xhi = m_forced_xrange->second;
	}
	if (m_forced_yrange.has_value()) {
		ylo = m_forced_yrange->first;
		yhi = m_forced_yrange->second;
	}

	const Axis dataToX = Axis::across(xlo, xhi, left, pw, m_reverse_x, m_x_scale);
	const Axis dataToY = Axis::up(ylo, yhi, top, ph, m_reverse_y, m_y_scale);

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	draw_x_axis(p, fm, dataToX, left, top, pw, ph, m_x_tick_labels);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph, m_y_tick_labels);
	draw_y_name(p, fm, m_y_label, top, ph);

	// Title
	renderTitle(p, left, pw, top);

	// Clip to plot area
	clip_to(p, QRect(left, top, pw, ph));

	int ngroups = (int)m_group_data.size();

	// Draw ellipses first (behind points).
	if (m_show_ellipses)
	{
		for (int g = 0; g < ngroups; g++)
		{
			auto &gd = m_group_data[g];
			if (!gd.ellipse_valid) continue;

			QColor ec = group_color(gd.color_index);
			Qt::PenStyle ps = styled ? STYLE_PENS[gd.style_index % NUM_STYLE_PENS] : Qt::SolidLine;
			int alpha = styled ? FILL_ALPHAS[gd.style_index % NUM_STYLE_PENS] : 30;

			// Build parametric ellipse path in data coordinates,
			// then map to pixel coordinates.
			QPainterPath path;
			double ca = std::cos(gd.ellipse_angle);
			double sa = std::sin(gd.ellipse_angle);

			for (int i = 0; i <= ELLIPSE_SEGMENTS; i++)
			{
				double t = 2.0 * M_PI * i / ELLIPSE_SEGMENTS;
				double ex = gd.ellipse_a * std::cos(t);
				double ey = gd.ellipse_b * std::sin(t);
				// Rotate by ellipse angle
				double dx = ex * ca - ey * sa;
				double dy = ex * sa + ey * ca;

				double px = dataToX(gd.mean_x + dx);
				double py = dataToY(gd.mean_y + dy);

				if (i == 0)
					path.moveTo(px, py);
				else
					path.lineTo(px, py);
			}

			// Semi-transparent fill + styled border
			QColor fill_color = ec;
			fill_color.setAlpha(alpha);
			p.setBrush(fill_color);
			p.setPen(QPen(ec, 1.5, ps));
			p.drawPath(path);
		}
	}

	auto style_of = [styled](const GroupData &gd) { return styled ? STYLE_PENS[gd.style_index % NUM_STYLE_PENS] : Qt::SolidLine; };
	for (auto &gd : m_group_data)
		draw_regions(p, gd.contours, group_color(gd.color_index), true, Qt::SolidLine, false, dataToX, dataToY);

	// Draw points per group.
	for (int g = 0; g < ngroups && m_points_visible; g++)
	{
		auto &gd = m_group_data[g];
		QColor pc = group_color(gd.color_index);
		pc.setAlpha(180);

		size_t gn = std::min(gd.x.size(), gd.y.size());
		bool has_symbols = !gd.symbols.empty();

		// Click-to-source is enabled per group only when buildGroups received
		// a source_rows vector (i.e. setGroupedScatterData was called with
		// non-empty source_rows). Pooled-aggregate plots leave it empty.
		bool track_hits = m_collect_hits && !gd.source_rows.empty();

		if (has_symbols)
		{
			// Render text labels at each data point.
			QFont label_font = plot_font(SMALL_SIZE);
			label_font.setBold(true);
			p.setFont(label_font);
			QFontMetrics lfm(label_font);
			p.setPen(pc);
			p.setBrush(Qt::NoBrush);

			for (size_t i = 0; i < gn; i++) {
				double px = dataToX(gd.x[i]);
				double py = dataToY(gd.y[i]);
				const auto &sym = (i < gd.symbols.size()) ? gd.symbols[i] : gd.label;
				int tw = lfm.horizontalAdvance(sym);
				p.drawText(int(px) - tw / 2, int(py) + lfm.ascent() / 2, sym);
				if (track_hits && i < gd.source_rows.size()
				    && gd.source_rows[i] != INVALID_ROW) {
					HitTarget ht;
					ht.pos = QPointF(px, py);
					ht.source_row = gd.source_rows[i];
					m_hit_targets.push_back(ht);
				}
			}
		}
		else
		{
			// Draw markers (shape varies by style_index when styled).
			p.setPen(Qt::NoPen);
			p.setBrush(pc);
			for (size_t i = 0; i < gn; i++) {
				double px = dataToX(gd.x[i]);
				double py = dataToY(gd.y[i]);
				if (styled) {
					drawMarker(p, px, py, POINT_RADIUS, gd.style_index);
				} else {
					p.drawEllipse(QPointF(px, py), POINT_RADIUS, POINT_RADIUS);
				}
				if (track_hits && i < gd.source_rows.size()
				    && gd.source_rows[i] != INVALID_ROW) {
					HitTarget ht;
					ht.pos = QPointF(px, py);
					ht.source_row = gd.source_rows[i];
					m_hit_targets.push_back(ht);
				}
			}
		}
	}

	for (auto &gd : m_group_data)
		draw_regions(p, gd.contours, group_color(gd.color_index).darker(110), false, style_of(gd), m_points_visible, dataToX, dataToY);

	// Per-group OLS regression lines, drawn on top of points so the
	// trend is clearly visible against the scatter, but under the mean
	// markers (which always sit on top). Each line is clipped to its
	// own group's [min(x), max(x)] in data coordinates so disjoint
	// groups don't extrapolate across the whole panel — same convention
	// as ggplot's geom_smooth(method="lm").
	if (m_show_group_regression)
	{
		for (int g = 0; g < ngroups; g++)
		{
			auto &gd = m_group_data[g];
			if (!gd.reg_valid || gd.x.empty()) continue;

			double xmin = gd.x[0];
			double xmax = gd.x[0];
			for (size_t i = 1; i < gd.x.size(); i++) {
				if (gd.x[i] < xmin) xmin = gd.x[i];
				if (gd.x[i] > xmax) xmax = gd.x[i];
			}
			if (xmax <= xmin) continue; // pathological — all x identical

			double y0 = gd.reg_intercept + gd.reg_slope * xmin;
			double y1 = gd.reg_intercept + gd.reg_slope * xmax;

			QColor lc = group_color(gd.color_index).darker(110);
			Qt::PenStyle ps = styled ? STYLE_PENS[gd.style_index % NUM_STYLE_PENS] : Qt::SolidLine;
			p.setPen(QPen(lc, 2.0, ps));
			p.drawLine(QPointF(dataToX(xmin), dataToY(y0)),
			           QPointF(dataToX(xmax), dataToY(y1)));
		}
	}

	// LOESS smoothers, one per group, over the points and under the mean markers.
	if (m_loess_on)
	{
		for (int g = 0; g < ngroups; g++)
		{
			auto &gd = m_group_data[g];
			QColor lc = group_color(gd.color_index).darker(110);
			drawLoess(p, loessOf(gd.x, gd.y, gd.loess, gd.loess_done), lc, dataToX, dataToY);
		}
	}

	// Draw mean markers on top.
	if (m_show_means)
	{
		for (int g = 0; g < ngroups; g++)
		{
			auto &gd = m_group_data[g];
			QColor mc = group_color(gd.color_index);

			double px = dataToX(gd.mean_x);
			double py = dataToY(gd.mean_y);

			if (m_use_labels)
			{
				// Render mean as a large bold text label.
				// For styled groups, show the base group label (before the separator).
				QString display_label = gd.label;
				if (styled) {
					int sep = display_label.indexOf(QChar(0x1F));
					if (sep >= 0) display_label = display_label.left(sep);
				}

				QFont mean_font = plot_font(MEAN_SIZE);
				mean_font.setBold(true);
				p.setFont(mean_font);
				QFontMetrics mfm(mean_font);
				int tw = mfm.horizontalAdvance(display_label);

				// White halo for readability.
				QPainterPath text_path;
				text_path.addText(px - tw / 2.0, py + mfm.ascent() / 2.0, mean_font, display_label);
				p.setPen(QPen(pal().background, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				p.setBrush(Qt::NoBrush);
				p.drawPath(text_path);

				// Filled text.
				p.setPen(Qt::NoPen);
				p.setBrush(mc);
				p.drawPath(text_path);
			}
			else
			{
				// Draw a cross marker (+).
				p.setPen(QPen(mc, 2.5));
				p.drawLine(QPointF(px - MEAN_MARKER_SIZE, py),
				           QPointF(px + MEAN_MARKER_SIZE, py));
				p.drawLine(QPointF(px, py - MEAN_MARKER_SIZE),
				           QPointF(px, py + MEAN_MARKER_SIZE));

				// Filled marker behind the cross for emphasis.
				QColor fc = mc;
				fc.setAlpha(220);
				p.setPen(QPen(mc.darker(130), 1.2));
				p.setBrush(fc);
				if (styled) {
					drawMarker(p, px, py, POINT_RADIUS + 1.5, gd.style_index);
				} else {
					p.drawEllipse(QPointF(px, py), POINT_RADIUS + 1.5, POINT_RADIUS + 1.5);
				}
			}
		}
	}

	if (m_paths)
		renderPaths(p, QRectF(left, top, pw, ph), [&](double x, double y) { return QPointF(dataToX(x), dataToY(y)); });

	drawReferences(p, &dataToX, &dataToY, left, top, pw, ph);
	unclip(p);

	if (m_paths && !m_path_caption.isEmpty() && !m_facet_render_active)
		draw_caption(p, m_path_caption, left, top, pw);

	// Legend
	if (!m_facet_render_active)
		renderLegend(p, left, top, pw, ph);
}


// ── Paths ───────────────────────────────────────────────────────────

static double distance(const QPointF &a, const QPointF &b)
{
	return std::hypot(a.x() - b.x(), a.y() - b.y());
}

void PlotWidget::renderPaths(QPainter &p, const QRectF &frame, const std::function<QPointF(double, double)> &position)
{
	m_path_marks.clear();

	// Tracks first, fainter when there are many of them, and recorded for hovering and clicking (see TrackHit).
	size_t ntracks = 0;
	bool has_path = false;
	for (auto &gd : m_group_data)
	{
		ntracks += gd.path_tracks.size();
		if (!gd.path_x.empty()) has_path = true;
	}
	int alpha = ntracks <= 20 ? 140 : ntracks <= 100 ? 90 : ntracks <= 500 ? 55 : 35;
	if (has_path) alpha = alpha * 2 / 3;
	for (auto &gd : m_group_data)
	{
		const QColor full = group_color(gd.color_index);
		QColor color = full;
		color.setAlpha(alpha);
		for (auto &track : gd.path_tracks)
		{
			QPolygonF line;
			for (size_t i = 0; i < std::min(track.x.size(), track.y.size()); i++) line << position(track.x[i], track.y[i]);
			if (line.isEmpty()) continue;
			p.setPen(QPen(color, 1.0));
			p.setBrush(Qt::NoBrush);
			if (line.size() > 1) p.drawPolyline(line);
			else
			{
				p.setPen(Qt::NoPen);
				p.setBrush(color);
				p.drawEllipse(line.front(), 1.8, 1.8);
			}
			if (!m_collect_hits) continue;
			TrackHit hit;
			hit.bounds = line.boundingRect().adjusted(-0.5, -0.5, 0.5, 0.5);
			hit.points.assign(line.begin(), line.end());
			hit.lines.push_back(std::move(line));
			hit.rows = track.source_rows;
			hit.color = full;
			hit.label = track.label;
			m_track_hits.push_back(std::move(hit));
		}
	}

	// The paths: a line with a halo, a dot at each point, and an arrow at the last one.
	QColor halo = pal().background;
	halo.setAlpha(220);
	const bool styled = !m_style_labels.empty();
	struct Tip { QPointF pos, direction; QString name; QColor color; };
	std::vector<Tip> tips;
	auto mark = [&](const QPointF &a, const QPointF &b) {
		const int steps = std::max(1, int(distance(a, b) / 6));
		for (int k = 0; k <= steps; k++) m_path_marks.push_back(a + (b - a) * (double(k) / steps));
	};
	for (auto &gd : m_group_data)
	{
		const size_t n = std::min(gd.path_x.size(), gd.path_y.size());
		if (n == 0) continue;
		const QColor color = group_color(gd.color_index);
		QPolygonF points;
		for (size_t i = 0; i < n; i++) points << position(gd.path_x[i], gd.path_y[i]);
		const QPointF tip = points.back();
		double extent = 0, length = 0;
		for (int i = 0; i < points.size(); i++)
		{
			extent = std::max(extent, distance(points[i], tip));
			if (i > 0) length += distance(points[i - 1], points[i]);
			mark(points[std::max(i - 1, 0)], points[i]);
		}

		// The arrow head points in the direction of the last stretch of the path that is as long as the head, rather than
		// that of the last two points, which may be very close to each other. The line stops at the base of the head.
		// A path that is too short for an arrow is a dot.
		const double head = (extent >= 5.0) ? std::min(11.0, extent) : 0;
		QPolygonF line;
		QPointF direction(0, 0);
		if (head > 0)
		{
			int i = int(points.size()) - 2;
			while (distance(points[i], tip) < head) i--;
			// The point of the segment at the distance of the head: inside for i + 1, outside for i.
			double inside = 1, outside = 0;
			const QPointF segment = points[i + 1] - points[i];
			for (int k = 0; k < 30; k++)
			{
				const double middle = (inside + outside) / 2;
				(distance(points[i] + segment * middle, tip) < head ? inside : outside) = middle;
			}
			const QPointF base = points[i] + segment * outside;
			direction = (tip - base) / distance(tip, base);
			line = points.mid(0, i + 1);
			line << tip - direction * (head * 0.8);
		}

		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(halo, 4.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		if (line.size() > 1) p.drawPolyline(line);
		p.setPen(style_pen(color, 2.2, styled ? gd.style_index : -1));
		if (line.size() > 1) p.drawPolyline(line);

		// Dots that would touch each other are left out, but for the first one, where the path starts.
		const bool dots = n < 3 || length / double(n - 1) >= 8.0;
		p.setPen(QPen(halo, 0.8));
		p.setBrush(color);
		for (int i = 0; i < points.size(); i++)
		{
			const bool last = (i == points.size() - 1);
			if (last ? head == 0 : head > 0 && (i == 0 || (dots && distance(points[i], tip) > head)))
				p.drawEllipse(points[i], 3.0, 3.0);
		}
		if (head > 0)
		{
			const QPointF side(-direction.y() * head * 0.45, direction.x() * head * 0.45);
			const QPointF base = tip - direction * head;
			p.setPen(QPen(halo, 0.8));
			p.setBrush(color);
			p.drawPolygon(QPolygonF({ tip, base + side, tip - direction * (head * 0.75), base - side }));
		}
		if (!gd.path_name.isEmpty()) tips.push_back({ tip, direction, gd.path_name, color });
	}

	// The names, near the arrows: beyond the head if possible, otherwise around it, where they hide the least.
	QFont font = plot_font(12);
	font.setBold(true);
	QFontMetrics fm(font);
	// Inside the frame, and below the caption.
	const QRectF room = frame.adjusted(2, m_path_caption.isEmpty() ? 2 : 16, -2, -2);
	std::vector<QRectF> placed;
	auto gap = [](const QRectF &box, const QPointF &pt) {
		return std::hypot(std::max({ box.left() - pt.x(), pt.x() - box.right(), 0.0 }),
		                  std::max({ box.top() - pt.y(), pt.y() - box.bottom(), 0.0 }));
	};
	const size_t npaths = m_path_marks.size();
	for (auto &tip : tips)
	{
		const double w = fm.horizontalAdvance(tip.name), h = fm.ascent();
		const double start = std::hypot(tip.direction.x(), tip.direction.y()) > 0
		                     ? std::atan2(tip.direction.y(), tip.direction.x()) : -M_PI / 2;
		QRectF best;
		double best_cost = 1e300;
		for (int ring = 0; ring < 2; ring++)
		{
			for (int k = 0; k < 12; k++)
			{
				// 0, +30, -30, +60, -60... degrees from the direction of the arrow.
				const double angle = start + ((k % 2) ? 1 : -1) * ((k + 1) / 2) * M_PI / 6;
				const QPointF u(std::cos(angle), std::sin(angle));
				// The rectangle touches a circle around the tip.
				const double reach = std::min(std::abs(u.x()) > 1e-6 ? w / 2 / std::abs(u.x()) : 1e9,
				                              std::abs(u.y()) > 1e-6 ? h / 2 / std::abs(u.y()) : 1e9);
				const QPointF centre = tip.pos + u * (6 + 14 * ring + reach);
				const QRectF box(centre.x() - w / 2, centre.y() - h / 2, w, h);
				double cost = k + 8 * ring;
				if (!room.contains(box)) cost += 200;
				for (auto &other : placed)
				{
					const QRectF common = box.adjusted(-2, -1, 2, 1).intersected(other);
					if (!common.isEmpty()) cost += 60 + common.width() * common.height();
				}
				for (auto &other : tips)
				{
					if (&other == &tip) continue;
					if (box.adjusted(-4, -4, 4, 4).contains(other.pos)) cost += 40;
					// Closer to the arrow of another group, the name would be taken for that of this group.
					if (other.name != tip.name && gap(box, other.pos) < gap(box, tip.pos)) cost += 40;
				}
				const QRectF around = box.adjusted(-1, -1, 1, 1);
				for (size_t i = 0; i < npaths; i++)
					if (around.contains(m_path_marks[i])) cost += 6;
				if (cost < best_cost) { best_cost = cost; best = box; }
			}
		}
		placed.push_back(best);
		for (double x : { 0.0, 0.25, 0.5, 0.75, 1.0 })
			m_path_marks.push_back(QPointF(best.left() + x * best.width(), best.center().y()));

		QPainterPath text;
		text.addText(best.left(), best.bottom(), font, tip.name);
		p.setPen(QPen(pal().background, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.setBrush(Qt::NoBrush);
		p.drawPath(text);
		p.setPen(Qt::NoPen);
		p.setBrush(tip.color);
		p.drawPath(text);
	}
}


// ── Legend ───────────────────────────────────────────────────────────

// Width of the sample of a style in a legend.
static constexpr int STYLE_SAMPLE_WIDTH = 24;

// Sample of a style level in a legend: a line in its pen (that of its ellipses or curves), with its marker in the
// middle if the plot has markers.
static void drawStyleSample(QPainter &p, int x, int cy, int width, int style_index, bool marker = true)
{
	p.setPen(QPen(pal().axis, 1.5, STYLE_PENS[style_index % NUM_STYLE_PENS]));
	p.setBrush(Qt::NoBrush);
	p.drawLine(x, cy, x + width, cy);
	if (!marker) return;
	p.setPen(Qt::NoPen);
	p.setBrush(pal().axis);
	PlotWidget::drawMarker(p, x + width / 2.0, cy, 3.0, style_index);
}

bool PlotWidget::namedPaths() const
{
	return m_mode == Mode::GroupedScatter && m_paths
	    && std::any_of(m_group_data.begin(), m_group_data.end(), [](const GroupData &gd) { return !gd.path_x.empty(); });
}

QPoint PlotWidget::legendCorner(int left, int top, int pw, int ph, int width, int height) const
{
	const int right = left + pw - width - 8;
	const bool paths = m_mode == Mode::GroupedScatter && m_paths;
	const bool effects = m_mode == Mode::EffectsPlot && !m_eff_marks.empty();
	if (!paths && !effects) return QPoint(right, top + 8);
	const std::vector<QPointF> &marks = paths ? m_path_marks : m_eff_marks;
	// The top of an effects plot is already that of the room under its caption.
	const int upper = top + (paths && !m_path_caption.isEmpty() ? 22 : 8), lower = top + ph - height - 8;
	QPoint best;
	int best_count = std::numeric_limits<int>::max();
	for (QPoint corner : { QPoint(right, upper), QPoint(left + 8, upper), QPoint(right, lower), QPoint(left + 8, lower) })
	{
		const QRectF box(corner.x() - 4, corner.y() - 4, width + 8, height + 8);
		const int count = int(std::count_if(marks.begin(), marks.end(),
		                                    [&](const QPointF &mark) { return box.contains(mark); }));
		if (count < best_count) { best_count = count; best = corner; }
	}
	return best;
}

void PlotWidget::renderLegend(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_group_data.empty()) return;
	// The names of the groups are written along their paths: the legend only has the styles, if any.
	if (namedPaths() && m_style_labels.empty()) return;
	if (m_group_data.size() == 1 && m_group_data[0].label.isEmpty()) return;   // tracks without groups

	QFont font = plot_font(SMALL_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	int swatch = 10;
	int spacing = 4;
	int line_h = std::max(fm.height(), swatch) + 2;
	int padding = 6;

	if (!m_style_labels.empty())
	{
		renderStyledLegend(p, left, top, pw, ph, /*markers=*/!m_paths);
		return;
	}

	// ── Single-factor legend ──
	int ngroups = (int)m_group_data.size();

	int max_label_w = 0;
	for (auto &gd : m_group_data)
		max_label_w = std::max(max_label_w, fm.horizontalAdvance(gd.label));

	int legend_w = padding + swatch + spacing + max_label_w + padding;
	int legend_h = padding + ngroups * line_h + padding;

	const QPoint corner = legendCorner(left, top, pw, ph, legend_w, legend_h);
	const int lx = corner.x(), ly = corner.y();

	QColor bg = pal().background;
	bg.setAlpha(210);
	p.setPen(QPen(pal().grid, 1));
	p.setBrush(bg);
	p.drawRoundedRect(lx, ly, legend_w, legend_h, 3, 3);

	for (int g = 0; g < ngroups; g++)
	{
		QColor c = group_color(g);
		int ey = ly + padding + g * line_h;

		p.setPen(Qt::NoPen);
		p.setBrush(c);
		p.drawEllipse(QPointF(lx + padding + swatch / 2.0, ey + line_h / 2.0),
		              swatch / 2.0, swatch / 2.0);

		p.setPen(pal().axis);
		p.drawText(lx + padding + swatch + spacing,
		           ey + (line_h + fm.ascent() - fm.descent()) / 2,
		           m_group_data[g].label);
	}
}

// Legend in two sections: the colours (m_color_labels), then the line types and markers (m_style_labels).
void PlotWidget::renderStyledLegend(QPainter &p, int left, int top, int pw, int ph, bool markers)
{
	QFont font = plot_font(SMALL_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	int swatch = 10;
	int spacing = 4;
	int line_h = std::max(fm.height(), swatch) + 2;
	int padding = 6;

	int ncolors = namedPaths() ? 0 : (int)m_color_labels.size();
	int nstyles = (int)m_style_labels.size();

	// Measure widths.
	int max_color_w = 0;
	for (int i = 0; i < ncolors; i++)
		max_color_w = std::max(max_color_w, fm.horizontalAdvance(m_color_labels[i]));
	int max_style_w = 0;
	for (auto &lbl : m_style_labels)
		max_style_w = std::max(max_style_w, fm.horizontalAdvance(lbl));

	int line_sample_w = STYLE_SAMPLE_WIDTH;
	int content_w = std::max(swatch + spacing + max_color_w,
	                         line_sample_w + spacing + max_style_w);
	int legend_w = padding + content_w + padding;

	// Height: color entries + separator + style entries.
	int sep_h = (ncolors > 0) ? 6 : 0;
	int legend_h = padding + ncolors * line_h + sep_h + nstyles * line_h + padding;

	const QPoint corner = legendCorner(left, top, pw, ph, legend_w, legend_h);
	const int lx = corner.x(), ly = corner.y();

	QColor bg = pal().background;
	bg.setAlpha(210);
	p.setPen(QPen(pal().grid, 1));
	p.setBrush(bg);
	p.drawRoundedRect(lx, ly, legend_w, legend_h, 3, 3);

	// Color entries.
	for (int i = 0; i < ncolors; i++)
	{
		QColor c = group_color(i);
		int ey = ly + padding + i * line_h;

		p.setPen(Qt::NoPen);
		p.setBrush(c);
		p.drawEllipse(QPointF(lx + padding + swatch / 2.0, ey + line_h / 2.0),
		              swatch / 2.0, swatch / 2.0);

		p.setPen(pal().axis);
		p.drawText(lx + padding + swatch + spacing,
		           ey + (line_h + fm.ascent() - fm.descent()) / 2,
		           m_color_labels[i]);
	}

	// Separator line.
	int sep_y = ly + padding + ncolors * line_h + sep_h / 2;
	p.setPen(QPen(pal().grid, 1));
	if (sep_h > 0) p.drawLine(lx + padding, sep_y, lx + legend_w - padding, sep_y);

	// Style entries (line-style sample + marker + label).
	for (int i = 0; i < nstyles; i++)
	{
		int ey = ly + padding + ncolors * line_h + sep_h + i * line_h;
		int cy = ey + line_h / 2;

		drawStyleSample(p, lx + padding, cy, line_sample_w, i, markers);

		// Label
		p.setPen(pal().axis);
		p.drawText(lx + padding + line_sample_w + spacing,
		           ey + (line_h + fm.ascent() - fm.descent()) / 2,
		           m_style_labels[i]);
	}
}


void PlotWidget::renderBoxPlot(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_boxes.empty() && !(m_facet_render_active && m_forced_yrange && !m_facet_box_categories.empty())) return;

	int bottom = top + ph;
	bool has_secondary = !m_box_secondary_labels.empty();

	// Cluster boxes by primary_label, preserving first-seen order. In the
	// non-dodged path each primary has exactly one box; in the dodged path
	// each primary holds N boxes, one per secondary level present.
	std::vector<QString> cluster_order;
	std::map<QString, std::vector<int>> cluster_members;  // primary → indices into m_boxes
	for (int i = 0; i < (int)m_boxes.size(); i++)
	{
		auto &pk = m_boxes[i].primary_label.isEmpty() ? m_boxes[i].label : m_boxes[i].primary_label;
		if (cluster_members.find(pk) == cluster_members.end())
			cluster_order.push_back(pk);
		cluster_members[pk].push_back(i);
	}
	// In a faceted plot, every panel has the same categories in the same order, with an empty place for those that it
	// lacks, as in a bar chart.
	if (m_facet_render_active && !m_facet_box_categories.empty())
		cluster_order = m_facet_box_categories;
	// The boxes of a cluster follow the order of the legend.
	for (auto &item : cluster_members)
		std::stable_sort(item.second.begin(), item.second.end(), [this](int a, int b) {
			return m_boxes[a].secondary_index < m_boxes[b].secondary_index;
		});
	int nclusters = (int)cluster_order.size();
	if (nclusters == 0) return;

	// Y range: union of all whiskers and outliers.
	double ylo = 1e30, yhi = -1e30;
	for (auto &b : m_boxes)
	{
		ylo = std::min(ylo, b.whisker_lo);
		yhi = std::max(yhi, b.whisker_hi);
		for (double o : b.outliers) {
			ylo = std::min(ylo, o);
			yhi = std::max(yhi, o);
		}
	}
	double range = yhi - ylo;
	if (range < 1e-10) range = 1;
	double pad = range * 0.06;
	ylo -= pad;
	yhi += pad;
	m_references.cover(false, ylo, yhi);
	if (m_forced_yrange.has_value()) {
		ylo = m_forced_yrange->first;
		yhi = m_forced_yrange->second;
	}
	const Axis dataToY = Axis::up(ylo, yhi, top, ph, false, m_y_scale);

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph, m_y_tick_labels);
	draw_y_name(p, fm, m_y_label, top, ph);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);

	// Title
	renderTitle(p, left, pw, top);

	// Draw boxes — geometry split by cluster width and per-cluster member
	// count for dodged layout.
	clip_to(p, QRect(left, top, pw, ph));

	double cluster_width = (double)pw / nclusters;
	// Geometry of the slot of each box: its centre and width.
	auto slot_geometry = [&](int c, int k, int nmembers, double &cx, double &slot_w) {
		// Within a cluster, reserve 70% of the cluster width for the sub-boxes
		// (15% padding on each side). Sub-boxes are evenly spaced.
		// A lone cluster (single-variable boxplot) spans the whole plot, so
		// give each of its boxes at most a quarter of the width instead of
		// letting one box fill half the frame.
		double inner_frac = (nclusters == 1) ? std::min(0.70, 0.25 * nmembers) : 0.70;
		double inner_w = cluster_width * inner_frac;
		double inner_left = left + cluster_width * c + (cluster_width - inner_w) * 0.5;
		slot_w = inner_w / nmembers;
		cx = inner_left + slot_w * (k + 0.5);
	};

	// ── Violins: Gaussian kernel density of each box's values (bandwidth by Silverman's rule, as R's bw.nrd0),
	// trimmed to the range of the values. Each violin fills its slot where its density is highest (scale = "width"
	// in ggplot2), so that their shapes compare; the number of values shows in the points and the summary. ──
	struct Violin { std::vector<double> y, d; double scale = 0; };   // scale: pixels of half-width per unit of density
	std::vector<Violin> violins(m_boxes.size());
	if (m_box_violins)
	{
		const int K = 100;
		for (int c = 0; c < nclusters; c++)
		{
			auto &members = cluster_members[cluster_order[c]];
			for (int k = 0; k < (int)members.size(); k++)
			{
				const auto &v = m_boxes[members[k]].values;
				size_t n = v.size();
				if (n < 2 || v.back() <= v.front()) continue;
				double mean = 0;
				for (double x : v) mean += x;
				mean /= n;
				double ss = 0;
				for (double x : v) ss += (x - mean) * (x - mean);
				double sd = std::sqrt(ss / (n - 1));
				double iqr = quantile_sorted(v, 0.75) - quantile_sorted(v, 0.25);
				double spread = (iqr > 0) ? std::min(sd, iqr / 1.34) : sd;
				if (spread <= 0) continue;
				double h = 0.9 * spread * std::pow(double(n), -0.2);
				auto &vl = violins[members[k]];
				double dmax = 0;
				for (int i = 0; i < K; i++)
				{
					double y = v.front() + (v.back() - v.front()) * i / (K - 1);
					double sum = 0;
					for (double x : v)
					{
						double u = (y - x) / h;
						sum += std::exp(-0.5 * u * u);
					}
					double d = sum / (n * h * std::sqrt(2 * M_PI));
					vl.y.push_back(y);
					vl.d.push_back(d);
					dmax = std::max(dmax, d);
				}
				double cx, slot_w;
				slot_geometry(c, k, (int)members.size(), cx, slot_w);
				if (dmax > 0) vl.scale = slot_w * 0.45 / dmax;
			}
		}
	}
	// Half-width of a violin at value y (linear interpolation of its density), 0 outside its range.
	auto violin_half_width = [](const Violin &vl, double y) {
		if (vl.y.size() < 2 || y < vl.y.front() || y > vl.y.back()) return 0.0;
		double t = (y - vl.y.front()) / (vl.y.back() - vl.y.front()) * double(vl.y.size() - 1);
		size_t i = std::min(size_t(t), vl.y.size() - 2);
		double f = t - double(i);
		return (vl.d[i] * (1 - f) + vl.d[i + 1] * f) * vl.scale;
	};

	for (int c = 0; c < nclusters; c++)
	{
		auto &members = cluster_members[cluster_order[c]];
		int nmembers = (int)members.size();

		for (int k = 0; k < nmembers; k++)
		{
			int bi = members[k];
			auto &b = m_boxes[bi];
			double cx, slot_w;
			slot_geometry(c, k, nmembers, cx, slot_w);
			// The box takes 75% of its slot; inside a violin, it narrows to leave the violin visible.
			double box_width = m_box_violins ? slot_w * 0.18 : slot_w * 0.75;

			double ymed = dataToY(b.median);
			double yq1  = dataToY(b.q1);
			double yq3  = dataToY(b.q3);
			double ywlo = dataToY(b.whisker_lo);
			double ywhi = dataToY(b.whisker_hi);

			// Pick colors: single-color path uses pal().box_fill/pal().box_border; dodged
			// path uses the secondary-index palette slot with a translucent fill.
			QColor fill = pal().box_fill;
			QColor border = pal().box_border;
			if (has_secondary && b.secondary_index >= 0)
			{
				QColor c0 = group_color(b.secondary_index);
				fill = c0;
				fill.setAlpha(110);
				border = c0;
			}

			// Violin, behind the box.
			const auto &vl = violins[bi];
			bool has_violin = m_box_violins && vl.scale > 0 && !vl.y.empty();
			if (has_violin)
			{
				QPolygonF shape;
				for (size_t i = 0; i < vl.y.size(); i++)
					shape << QPointF(cx + vl.d[i] * vl.scale, dataToY(vl.y[i]));
				for (size_t i = vl.y.size(); i-- > 0; )
					shape << QPointF(cx - vl.d[i] * vl.scale, dataToY(vl.y[i]));
				QColor vfill = fill;
				vfill.setAlpha(has_secondary ? 70 : 110);
				p.setPen(QPen(border, 1.2));
				p.setBrush(vfill);
				p.drawPolygon(shape);
			}

			// Box (Q1 to Q3)
			p.setPen(QPen(border, 1.5));
			p.setBrush(m_box_violins ? pal().background : fill);
			p.drawRect(QRectF(cx - box_width / 2, yq3, box_width, yq1 - yq3));

			// Whiskers
			p.setPen(QPen(pal().axis, 1));
			p.drawLine(QPointF(cx, yq3), QPointF(cx, ywhi));    // top whisker
			p.drawLine(QPointF(cx, yq1), QPointF(cx, ywlo));    // bottom whisker
			double cap = m_box_violins ? 0 : box_width * 0.3;
			if (cap > 0)
			{
				p.drawLine(QPointF(cx - cap, ywhi), QPointF(cx + cap, ywhi));
				p.drawLine(QPointF(cx - cap, ywlo), QPointF(cx + cap, ywlo));
			}

			QColor point_color = (has_secondary && b.secondary_index >= 0) ? border : pal().point;
			if (m_box_points)
			{
				// Every value, jittered sideways (within the violin's outline when there is one): fainter when there are
				// many. Each one with a source row is a click target. Outliers are among them, so they are not drawn
				// again.
				size_t n = b.values.size();
				QColor pc = point_color;
				pc.setAlpha(n <= 50 ? 200 : n <= 300 ? 140 : n <= 2000 ? 90 : 50);
				p.setPen(Qt::NoPen);
				p.setBrush(pc);
				double half = slot_w * 0.30;
				bool track_hits = m_collect_hits && b.rows.size() == n;
				const double r = 2.3;
				for (size_t i = 0; i < n; i++)
				{
					uint64_t key = (uint64_t(bi) << 32) ^ uint64_t(i);
					double h = has_violin ? std::min(half, 0.85 * violin_half_width(vl, b.values[i])) : half;
					QPointF pt(cx + eda::jitter(key) * h, dataToY(b.values[i]));
					p.drawEllipse(pt, r, r);
					if (track_hits && b.rows[i] != INVALID_ROW) {
						HitTarget ht;
						ht.pos = pt;
						ht.source_row = b.rows[i];
						m_hit_targets.push_back(ht);
					}
				}
			}
			else
			{
				// Outliers (use secondary color when present, pal().point otherwise)
				p.setPen(Qt::NoPen);
				p.setBrush(point_color);
				bool track_hits = m_collect_hits && !b.outlier_rows.empty();
				for (size_t kk = 0; kk < b.outliers.size(); kk++) {
					double oy = dataToY(b.outliers[kk]);
					p.drawEllipse(QPointF(cx, oy), POINT_RADIUS, POINT_RADIUS);
					if (track_hits && kk < b.outlier_rows.size()
					    && b.outlier_rows[kk] != INVALID_ROW) {
						HitTarget ht;
						ht.pos = QPointF(cx, oy);
						ht.source_row = b.outlier_rows[kk];
						m_hit_targets.push_back(ht);
					}
				}
			}

			// Median, over the points.
			p.setPen(QPen(border, 2));
			p.drawLine(QPointF(cx - box_width / 2, ymed), QPointF(cx + box_width / 2, ymed));

			// Mean: red diamond with a white outline so it stays visible
			// over the median line and coloured fills.
			if (m_show_means)
			{
				double my = dataToY(b.mean);
				double r = std::clamp(box_width * 0.12, 4.0, 7.0);
				QPolygonF diamond;
				diamond << QPointF(cx, my - r) << QPointF(cx + r, my)
				        << QPointF(cx, my + r) << QPointF(cx - r, my);
				p.setPen(QPen(pal().background, 1.0));
				p.setBrush(pal().mean_marker);
				p.drawPolygon(diamond);
			}
		}
	}

	drawReferences(p, nullptr, &dataToY, left, top, pw, ph);
	unclip(p);

	// One label per cluster, centred under it.
	p.setPen(QPen(pal().axis, 1));
	if (m_x_tick_labels) draw_category_labels(p, fm, cluster_order, [&](int c) { return left + cluster_width * (c + 0.5); }, cluster_width,
	                     bottom + 4 + fm.ascent() + 2, left - m_category_label_margin, left + pw + m_category_label_margin);

	// Legend for the secondary grouping (when active).
	if (has_secondary && !m_facet_render_active)
	{
		int swatch = 10;
		int spacing = 4;
		int line_h = std::max(fm.height(), swatch) + 2;
		int padding = 6;
		int nlevels = (int)m_box_secondary_labels.size();

		int max_lbl = 0;
		for (auto &lbl : m_box_secondary_labels)
			max_lbl = std::max(max_lbl, fm.horizontalAdvance(lbl));

		int legend_w = padding + swatch + spacing + max_lbl + padding;
		int legend_h = padding + nlevels * line_h + padding;
		int lx = left + pw - legend_w - 8;
		int ly = top + 8;
		(void)legend_h;

		for (int i = 0; i < nlevels; i++)
		{
			QColor c0 = group_color(i);
			int ey = ly + padding + i * line_h;
			p.setPen(Qt::NoPen);
			p.setBrush(c0);
			p.drawRect(QRectF(lx + padding, ey + (line_h - swatch) / 2.0, swatch, swatch));
			p.setPen(pal().axis);
			p.drawText(lx + padding + swatch + spacing,
			           ey + (line_h + fm.ascent() - fm.descent()) / 2,
			           m_box_secondary_labels[i]);
		}
	}
}


void PlotWidget::renderHistogram(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_bins.empty()) return;

	int bottom = top + ph;
	int nbins = (int)m_bins.size();
	bool grouped = !m_hist_group_labels.empty();
	int ng = (int)m_hist_group_labels.size();

	// Density only: no bars, the curves alone (filled), with axes that cover them.
	// A panel of a faceted plot with too few values for a curve then stays empty.
	const bool bars = m_hist_bars;

	// X range from bins (or from the curves, without bars), unless an outer
	// caller (faceting) forced a shared range so all panels are visually
	// comparable.
	double xlo = m_bins.front().lo;
	double xhi = m_bins.back().hi;
	if (!bars) {
		xlo = 1e300; xhi = -1e300;
		for (const auto &c : m_density_curves)
			for (double v : c.x) { xlo = std::min(xlo, v); xhi = std::max(xhi, v); }
		if (xhi <= xlo) { xlo = m_bins.front().lo; xhi = m_bins.back().hi; }
	}
	m_references.cover(true, xlo, xhi);
	if (m_forced_xrange.has_value()) {
		xlo = m_forced_xrange->first;
		xhi = m_forced_xrange->second;
	}

	// Y range: 0 to max count. In the grouped case, the per-bin maximum is
	// the largest single-group count in any bin (overlay layout, not stacked).
	int max_count = 0;
	if (grouped)
	{
		for (auto &b : m_bins) {
			for (int c : b.group_counts) max_count = std::max(max_count, c);
		}
	}
	else
	{
		for (auto &b : m_bins) max_count = std::max(max_count, b.count);
	}

	double ymax = bars ? (double)max_count : 0.0;

	// If density curves are present, ensure the Y range covers each curve's
	// peak — every curve shares the same Y axis with the histogram bars.
	if (m_show_density) {
		for (const auto &c : m_density_curves) {
			for (double v : c.y) ymax = std::max(ymax, v);
		}
	}

	double yhi = ymax * 1.08;
	if (bars && yhi < 1) yhi = 1;
	if (yhi <= 0) yhi = 1;
	double zero = 0;
	m_references.cover(false, zero, yhi);
	// Faceted shared-y: outer caller has already computed the global max and
	// supplied it via m_forced_yrange (upper bound only; the lower bound
	// stays at 0 for count histograms).
	if (m_forced_yrange.has_value()) {
		yhi = m_forced_yrange->second;
		if (yhi <= 0) yhi = 1;
	}

	const Axis dataToX = Axis::across(xlo, xhi, left, pw, false, m_x_scale);
	Axis dataToY = Axis::up(0, yhi, top, ph);
	if (bars) dataToY.format = Axis::Format::Count;   // counts are whole numbers; densities are not

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	draw_x_axis(p, fm, dataToX, left, top, pw, ph, m_x_tick_labels);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph, m_y_tick_labels);
	draw_y_name(p, fm, m_y_label, top, ph);

	// Title
	renderTitle(p, left, pw, top);

	// Draw bars
	clip_to(p, QRect(left, top, pw, ph));

	if (!bars)
	{
		// Density only: no bars.
	}
	else if (!grouped)
	{
		// Single-series histogram (original behavior).
		for (int i = 0; i < nbins; i++)
		{
			double x1 = dataToX(m_bins[i].lo);
			double x2 = dataToX(m_bins[i].hi);
			double y1 = dataToY(m_bins[i].count);
			double y2 = dataToY(0);

			p.setPen(QPen(pal().bar_border, 1));
			p.setBrush(pal().bar_fill);
			p.drawRect(QRectF(x1, y1, x2 - x1, y2 - y1));
		}
	}
	else
	{
		// Grouped (overlaid) histogram: each bin draws ng translucent
		// rectangles, one per group. Bins share the same x edges; per-group
		// counts come from HistBin::group_counts. The fill is translucent so
		// overlapping bars remain legible; outline keeps each level
		// individually traceable.
		for (int i = 0; i < nbins; i++)
		{
			double x1 = dataToX(m_bins[i].lo);
			double x2 = dataToX(m_bins[i].hi);
			double y0 = dataToY(0);

			// Draw groups in reverse so the first group ends up on top
			// (matches first-seen palette ordering in the legend).
			for (int g = ng - 1; g >= 0; g--)
			{
				int cnt = (g < (int)m_bins[i].group_counts.size())
					? m_bins[i].group_counts[g] : 0;
				if (cnt <= 0) continue;
				double y1 = dataToY(cnt);
				QColor c0 = group_color(g);
				QColor fill = c0; fill.setAlpha(100);
				p.setPen(QPen(c0, 1));
				p.setBrush(fill);
				p.drawRect(QRectF(x1, y1, x2 - x1, y0 - y1));
			}
		}
	}

	// Density curve overlay(s). One curve for single-series histograms;
	// one per group when the histogram is a grouped overlay. Per-group
	// curves use pal().groups[color_index] to match the matching bar fill
	// (slight darkening keeps the line readable against the translucent
	// bar fill).
	if (m_show_density)
	{
		for (const auto &c : m_density_curves)
		{
			if (c.x.size() < 2) continue;
			QPainterPath path;
			bool started = false;
			for (size_t i = 0; i < c.x.size(); i++)
			{
				double px = dataToX(c.x[i]);
				double py = dataToY(c.y[i]);
				if (!started) { path.moveTo(px, py); started = true; }
				else          { path.lineTo(px, py); }
			}
			QColor pen_color = (c.color_index >= 0)
				? group_color(c.color_index).darker(115)
				: pal().density;
			if (!bars)
			{
				// Filled down to 0, translucent so that overlapping curves stay visible.
				QPainterPath area = path;
				area.lineTo(dataToX(c.x.back()), dataToY(0));
				area.lineTo(dataToX(c.x.front()), dataToY(0));
				area.closeSubpath();
				QColor fill = (c.color_index >= 0) ? group_color(c.color_index) : pal().density;
				fill.setAlpha(grouped ? 60 : 80);
				p.setPen(Qt::NoPen);
				p.setBrush(fill);
				p.drawPath(area);
			}
			p.setPen(QPen(pen_color, 2.0));
			p.setBrush(Qt::NoBrush);
			p.drawPath(path);
		}
	}

	drawReferences(p, &dataToX, &dataToY, left, top, pw, ph);
	unclip(p);

	// Legend for the grouped overlay.
	if (grouped && !m_facet_render_active)
	{
		int swatch = 10;
		int spacing = 4;
		int line_h = std::max(fm.height(), swatch) + 2;
		int padding = 6;
		int nlevels = ng;

		int max_lbl = 0;
		for (auto &lbl : m_hist_group_labels)
			max_lbl = std::max(max_lbl, fm.horizontalAdvance(lbl));

		int legend_w = padding + swatch + spacing + max_lbl + padding;
		int legend_h = padding + nlevels * line_h + padding;
		int lx = left + pw - legend_w - 8;
		int ly = top + 8;
		(void)legend_h;

		for (int i = 0; i < nlevels; i++)
		{
			QColor c0 = group_color(i);
			QColor fill = c0; fill.setAlpha(100);
			int ey = ly + padding + i * line_h;
			p.setPen(QPen(c0, 1));
			p.setBrush(fill);
			p.drawRect(QRectF(lx + padding, ey + (line_h - swatch) / 2.0, swatch, swatch));
			p.setPen(pal().axis);
			p.drawText(lx + padding + swatch + spacing,
			           ey + (line_h + fm.ascent() - fm.descent()) / 2,
			           m_hist_group_labels[i]);
		}
	}
}


void PlotWidget::setReferences(PlotReferences references)
{
	if (m_references == references) return;
	m_references = std::move(references);
	m_cache_valid = false;
	update();
}

std::pair<bool, bool> PlotWidget::numericAxes() const
{
	switch (m_mode)
	{
	case Mode::Scatter:
	case Mode::GroupedScatter:
	case Mode::Histogram:
	case Mode::LinePlot:
	case Mode::PpcDiscrete:
	case Mode::Surface:     return { true, true };
	case Mode::EffectsPlot: return { m_eff_level_labels.empty(), true };
	case Mode::Ridges:      return { true, false };
	case Mode::BoxPlot:
	case Mode::BarChart:    return { false, true };
	case Mode::Facet:       break;
	default:                return { false, false };
	}
	const bool y = !m_facet_separate_y;
	switch (m_facet_inner_mode)
	{
	case FacetInnerMode::Scatter:
	case FacetInnerMode::GroupedScatter:
	case FacetInnerMode::Histogram:      return { true, y };
	case FacetInnerMode::EffectsPlot:    return { m_facet_eff_level_labels.empty(), y };
	case FacetInnerMode::Ridges:         return { true, false };
	case FacetInnerMode::BoxPlot:
	case FacetInnerMode::BarChart:       return { false, y };
	case FacetInnerMode::Heatmap:        break;
	}
	return { false, false };
}

void PlotWidget::drawReferences(QPainter &p, const Axis *x_axis, const Axis *y_axis, int left, int top, int pw, int ph) const
{
	if (m_references.isEmpty()) return;
	const QFont saved = p.font();
	const QRectF frame(left, top, pw, ph);
	auto inside = [](double v, double from, double length) { return v >= from - 0.5 && v <= from + length + 0.5; };

	// The lines, then their labels, so that no line crosses one.
	p.setPen(QPen(pal().refline, 1.5, Qt::DashLine));
	if (y_axis)
		for (auto &line : m_references.horizontal)
			if (const double y = (*y_axis)(line.value); inside(y, top, ph)) p.drawLine(QPointF(left, y), QPointF(left + pw, y));
	if (x_axis)
		for (auto &line : m_references.vertical)
			if (const double x = (*x_axis)(line.value); inside(x, left, pw)) p.drawLine(QPointF(x, top), QPointF(x, top + ph));

	std::vector<QRectF> placed;
	auto free = [&](const QRectF &r) {
		return frame.contains(r) && std::none_of(placed.begin(), placed.end(), [&](const QRectF &o) { return o.intersects(r); });
	};
	auto write = [&](const QRectF &r, const QString &text, const QColor &color) {
		QColor background = pal().background;
		background.setAlpha(200);
		p.setPen(Qt::NoPen);
		p.setBrush(background);
		p.drawRoundedRect(r, 2, 2);
		p.setPen(color);
		p.drawText(r, Qt::AlignCenter, text);
		placed.push_back(r);
	};

	// The notes, centered on their positions, but within the frame.
	const QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	const QFontMetricsF fm(font);
	if (x_axis && y_axis)
		for (auto &note : m_references.notes)
		{
			const double x = (*x_axis)(note.x), y = (*y_axis)(note.y);
			if (!inside(x, left, pw) || !inside(y, top, ph)) continue;
			const QSizeF size = fm.boundingRect(QRectF(0, 0, 1e4, 1e4), Qt::AlignCenter, note.text).size() + QSizeF(4, 0);
			QRectF r(QPointF(x - size.width() / 2, y - size.height() / 2), size);
			r.moveLeft(std::max(left + 1.0, std::min(r.left(), left + pw - 1 - r.width())));
			r.moveTop(std::max(top + 1.0, std::min(r.top(), top + ph - 1 - r.height())));
			write(r, note.text, pal().axis);
		}

	// The labels of the lines: at the left end of a horizontal line, above it, and at the top of a vertical one, on its
	// right. Each has other places if this one is taken. A label without any room is left out.
	const QFont small = plot_font(SMALL_SIZE);
	p.setFont(small);
	const QFontMetricsF sfm(small);
	const double h = sfm.height();
	if (y_axis)
		for (auto &line : m_references.horizontal)
		{
			const double y = (*y_axis)(line.value), w = sfm.horizontalAdvance(line.label) + 4;
			if (line.label.isEmpty() || !inside(y, top, ph)) continue;
			for (auto &corner : { QPointF(left + 3, y - h - 2), QPointF(left + 3, y + 2), QPointF(left + pw - w - 3, y - h - 2),
			                      QPointF(left + pw - w - 3, y + 2) })
				if (const QRectF r(corner, QSizeF(w, h)); free(r))
				{
					write(r, line.label, pal().muted);
					break;
				}
		}
	const bool caption = !m_facet_render_active && ((m_mode == Mode::BarChart && !m_bar_caption.isEmpty())
		|| ((m_mode == Mode::EffectsPlot || m_mode == Mode::Surface) && !m_eff_caption.isEmpty()) || (m_paths && !m_path_caption.isEmpty()));
	if (x_axis)
		for (auto &line : m_references.vertical)
		{
			const double x = (*x_axis)(line.value), w = sfm.horizontalAdvance(line.label) + 4;
			if (line.label.isEmpty() || !inside(x, left, pw)) continue;
			bool done = false;
			for (int row = 0; row < 6 && !done; row++)
				for (double from : { x + 3, x - w - 3 })
					if (const QRectF r(from, top + 3 + (caption ? 14 : 0) + row * (h + 1), w, h); !done && free(r))
					{
						write(r, line.label, pal().muted);
						done = true;
					}
		}
	p.setFont(saved);
}

int PlotWidget::ridgeLabelWidth(const QFontMetrics &fm, const std::vector<QString> &labels, int limit)
{
	int widest = 0;
	for (auto &label : labels) widest = std::max(widest, fm.horizontalAdvance(label));
	return std::min(widest, limit);
}

void PlotWidget::renderRidges(QPainter &p, int left, int top, int pw, int ph)
{
	const int nrows = int(m_ridge_rows.size());
	if (nrows == 0) return;
	QFont font = plot_font(TEXT_SIZE);
	int label_width = m_ridge_label_width;
	if (!m_facet_render_active)
	{
		// The names of the rows may need more room than the numbers of another axis.
		const QFontMetrics fm(font);
		label_width = ridgeLabelWidth(fm, m_ridge_rows, std::max(40, pw / 3));
		const int lead = std::max(0, label_width + 20 + fm.descent() + 2 - MARGIN_LEFT);
		left += lead;
		pw -= lead;
	}
	if (pw < 10) return;

	double xlo = 1e300, xhi = -1e300, yhi = 0;
	for (auto &ridge : m_ridges)
	{
		for (auto *values : { &ridge.x, &ridge.values })
			for (double v : *values) { xlo = std::min(xlo, v); xhi = std::max(xhi, v); }
		for (double v : ridge.y) yhi = std::max(yhi, v - ridge.row);
	}
	if (xlo > xhi) { xlo = 0; xhi = 1; }
	if (!(xhi > xlo)) { xlo -= 0.5; xhi += 0.5; }
	m_references.cover(true, xlo, xhi);
	if (m_forced_xrange) std::tie(xlo, xhi) = *m_forced_xrange;
	// The base of the first row is at 0, and that of the last one at 1 - nrows.
	double ylo = 0.7 - nrows;
	yhi = std::max(yhi, 0.4) + 0.1;
	if (m_facet_render_active && m_forced_yrange) std::tie(ylo, yhi) = *m_forced_yrange;

	const Axis dataToX = Axis::across(xlo, xhi, left, pw, false, m_x_scale);
	const Axis dataToY = Axis::up(ylo, yhi, top, ph);
	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	draw_x_axis(p, fm, dataToX, left, top, pw, ph, m_x_tick_labels);
	draw_x_name(p, fm, m_x_label, left, pw, top + ph);
	draw_y_name(p, fm, m_y_label, top, ph);
	renderTitle(p, left, pw, top);

	// The names of the rows, in smaller letters if the rows are close to each other.
	const double spacing = std::abs(dataToY(-1) - dataToY(0));
	QFont name_font = font;
	name_font.setPixelSize(std::clamp(int(spacing), 7, 11));
	const QFontMetrics nfm(name_font);
	LabelRow names;
	p.setFont(name_font);
	for (int row = 0; row < nrows; row++)
	{
		const double y = dataToY(-row);
		const double half = name_font.pixelSize() / 2.0;
		const bool named = names.place(y - half, y + half);
		// Very many rows: the lines of those that are named.
		if (!named && spacing < 4) continue;
		p.setPen(QPen(pal().grid, 1));
		p.drawLine(QPointF(left + 1, y), QPointF(left + pw - 1, y));
		p.setPen(QPen(pal().axis, 1));
		p.drawLine(QPointF(left - 4, y), QPointF(left, y));
		if (!named || !m_y_tick_labels) continue;
		QString name = m_ridge_rows[size_t(row)];
		if (nfm.horizontalAdvance(name) > label_width) name = nfm.elidedText(name, Qt::ElideRight, label_width);
		p.drawText(QPointF(left - 6 - nfm.horizontalAdvance(name), y + nfm.ascent() / 2.0 - 1), name);
	}
	p.setFont(font);

	// From the top to the bottom, so that a curve is over the row above it.
	clip_to(p, QRect(left, top, pw, ph));
	std::vector<const Ridge*> order;
	for (auto &ridge : m_ridges) order.push_back(&ridge);
	std::stable_sort(order.begin(), order.end(), [](auto *a, auto *b) { return a->row < b->row; });
	for (auto *ridge : order)
	{
		const QColor color = group_color(colorSlot(ridge->color_index));
		const double base = -ridge->row;
		p.setPen(QPen(color.darker(115), 1.3));
		for (double v : ridge->values)
			p.drawLine(QPointF(dataToX(v), dataToY(base)), QPointF(dataToX(v), dataToY(base + 0.35)));
		if (ridge->x.size() < 2) continue;
		QPainterPath path(QPointF(dataToX(ridge->x[0]), dataToY(base + ridge->y[0])));
		for (size_t i = 1; i < ridge->x.size(); i++) path.lineTo(dataToX(ridge->x[i]), dataToY(base + ridge->y[i]));
		QPainterPath area = path;
		area.lineTo(dataToX(ridge->x.back()), dataToY(base));
		area.lineTo(dataToX(ridge->x.front()), dataToY(base));
		area.closeSubpath();
		QColor fill = mix_colors(pal().background, color, 0.55);
		fill.setAlpha(225);
		p.fillPath(area, fill);
		p.setBrush(Qt::NoBrush);
		p.drawPath(path);
	}
	drawReferences(p, &dataToX, nullptr, left, top, pw, ph);
	unclip(p);
}

void PlotWidget::renderBarChart(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_bar_labels.empty()) return;

	int bottom = top + ph;
	int nbars = (int)m_bar_labels.size();
	bool grouped = !m_bar_group_labels.empty();
	int ng = grouped ? (int)m_bar_group_labels.size() : 1;

	// The legend of the groups goes to the right of the plot, outside it, so that it never hides a bar (stacked
	// bars reach the top of the plot). In a faceted grid, the grid draws one legend for all the panels.
	QFont legend_font = plot_font(TEXT_SIZE);
	QFontMetrics lfm(legend_font);
	const int swatch = 10, spacing = 4, padding = 6;
	const int line_h = std::max(lfm.height(), swatch) + 2;
	bool outer_legend = grouped && !m_facet_render_active;
	int legend_w = 0;
	if (outer_legend)
	{
		int max_lbl = 0;
		for (auto &lbl : m_bar_group_labels)
			max_lbl = std::max(max_lbl, lfm.horizontalAdvance(lbl));
		legend_w = padding + swatch + spacing + max_lbl + padding;
		pw = std::max(40, pw - legend_w - 10);
	}

	// The bars as values[g][c]: given (setBarValueData), or the counts.
	std::vector<std::vector<double>> values(size_t(ng), std::vector<double>(size_t(nbars), std::nan("")));
	if (!m_bar_values.empty())
	{
		for (int g = 0; g < ng && g < (int)m_bar_values.size(); g++)
			for (int c = 0; c < nbars && c < (int)m_bar_values[g].size(); c++)
				values[g][c] = m_bar_values[g][c];
	}
	else if (grouped)
	{
		for (int g = 0; g < ng && g < (int)m_bar_grouped_counts.size(); g++)
			for (int c = 0; c < nbars && c < (int)m_bar_grouped_counts[g].size(); c++)
				values[g][c] = m_bar_grouped_counts[g][c];
	}
	else
	{
		for (int c = 0; c < nbars && c < (int)m_bar_counts.size(); c++)
			values[0][c] = m_bar_counts[c];
	}
	auto err = [&](const std::vector<std::vector<double>> &e, int g, int c) {
		return (g < (int)e.size() && c < (int)e[g].size()) ? e[g][c] : std::nan("");
	};
	bool has_errors = !m_bar_err_lo.empty() && !m_bar_err_hi.empty();

	// Stacking needs several groups and no error bars. 100 % bars rescale each category to its total.
	BarLayout layout = (grouped && !has_errors) ? m_bar_layout : BarLayout::Dodge;
	if (layout == BarLayout::Fill)
	{
		for (int c = 0; c < nbars; c++)
		{
			double total = 0;
			for (int g = 0; g < ng; g++)
				if (std::isfinite(values[g][c]) && values[g][c] > 0) total += values[g][c];
			for (int g = 0; g < ng; g++)
				values[g][c] = (total > 0 && std::isfinite(values[g][c])) ? 100.0 * values[g][c] / total : std::nan("");
		}
	}

	// ── Y range: from 0 to the tallest bar (stack), error bar, or below 0 for negative values ──
	double ylo = 0, yhi = 0;
	for (int c = 0; c < nbars; c++)
	{
		double stack_pos = 0, stack_neg = 0;
		for (int g = 0; g < ng; g++)
		{
			double v = values[g][c];
			if (!std::isfinite(v)) continue;
			if (layout == BarLayout::Dodge)
			{
				ylo = std::min(ylo, v);
				yhi = std::max(yhi, v);
				double lo = err(m_bar_err_lo, g, c), hi = err(m_bar_err_hi, g, c);
				if (std::isfinite(lo)) ylo = std::min(ylo, lo);
				if (std::isfinite(hi)) yhi = std::max(yhi, hi);
			}
			else if (v >= 0) stack_pos += v;
			else stack_neg += v;
		}
		yhi = std::max(yhi, stack_pos);
		ylo = std::min(ylo, stack_neg);
	}
	if (layout == BarLayout::Fill)
	{
		ylo = 0;
		yhi = 100;
	}
	else
	{
		if (!m_bar_reference_lines.empty()) yhi = std::max(yhi, m_bar_reference_lines.front());
		double span = yhi - ylo;
		if (span <= 0) span = 1;
		if (yhi > 0) yhi += span * 0.08;
		if (ylo < 0) ylo -= span * 0.08;
		if (yhi <= ylo) yhi = ylo + 1;
	}
	m_references.cover(false, ylo, yhi);
	if (m_forced_yrange.has_value() && m_forced_yrange->second > m_forced_yrange->first)
	{
		ylo = m_forced_yrange->first;
		yhi = m_forced_yrange->second;
	}
	Axis dataToY = Axis::up(ylo, yhi, top, ph);
	dataToY.format = Axis::Format::Long;
	dataToY.inclusive = true;
	double base_y = dataToY(std::clamp(0.0, ylo, yhi));

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	QFont font = p.font();
	draw_y_axis(p, fm, dataToY, left, top, pw, ph, m_y_tick_labels);
	draw_y_name(p, fm, m_y_label, top, ph);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);

	// Title, and the caption under it (not in the panels of a faceted plot, where it would repeat).
	renderTitle(p, left, pw, top);
	if (!m_bar_caption.isEmpty() && !m_facet_render_active)
	{
		draw_caption(p, m_bar_caption, left, top, pw);
		p.setFont(font);
	}

	// Draw bars
	clip_to(p, QRect(left, top, pw, ph));

	double bar_area = (double)pw / nbars;
	auto bar_colors = [&](int g) -> std::pair<QColor, QColor> {
		if (!grouped) return { pal().bar_fill, pal().bar_border };
		QColor c0 = group_color(g);
		return { c0, c0.darker(120) };
	};
	auto draw_error_bar = [&](double cx, double half_w, int g, int c) {
		double lo = err(m_bar_err_lo, g, c), hi = err(m_bar_err_hi, g, c);
		if (!std::isfinite(lo) || !std::isfinite(hi)) return;
		double cap = std::min(5.0, half_w * 0.5);
		p.setPen(QPen(pal().axis, 1.3));
		p.drawLine(QPointF(cx, dataToY(lo)), QPointF(cx, dataToY(hi)));
		p.drawLine(QPointF(cx - cap, dataToY(lo)), QPointF(cx + cap, dataToY(lo)));
		p.drawLine(QPointF(cx - cap, dataToY(hi)), QPointF(cx + cap, dataToY(hi)));
	};

	if (layout == BarLayout::Dodge)
	{
		// Each category gets ng bars side by side. The inner region uses 70% of the category width with 15%
		// padding on each side; each bar takes 80% of its slot (the whole region for a single series).
		double inner_w = bar_area * 0.70;
		double slot_w = inner_w / ng;
		double sub_bar_w = grouped ? slot_w * 0.80 : slot_w;

		for (int i = 0; i < nbars; i++)
		{
			double inner_left = left + bar_area * i + (bar_area - inner_w) * 0.5;
			for (int g = 0; g < ng; g++)
			{
				double v = values[g][i];
				if (!std::isfinite(v)) continue;
				double x = inner_left + slot_w * g + (slot_w - sub_bar_w) * 0.5;
				auto [fill, border] = bar_colors(g);
				if (v != 0)
				{
					double y1 = dataToY(v);
					p.setPen(QPen(border, 1));
					p.setBrush(fill);
					p.drawRect(QRectF(x, std::min(y1, base_y), sub_bar_w, std::abs(base_y - y1)));
				}
				if (has_errors)
					draw_error_bar(x + sub_bar_w * 0.5, sub_bar_w * 0.5, g, i);
			}
		}
	}
	else
	{
		// Stacked: the groups of a category on top of each other, in legend order from the bottom. Under Fill, the
		// share of each segment is written in it when it fits.
		double bar_w = bar_area * 0.70;
		for (int i = 0; i < nbars; i++)
		{
			double x = left + bar_area * i + (bar_area - bar_w) * 0.5;
			double pos = 0, neg = 0;
			for (int g = 0; g < ng; g++)
			{
				double v = values[g][i];
				if (!std::isfinite(v) || v == 0) continue;
				double from = (v > 0) ? pos : neg;
				double to = from + v;
				(v > 0 ? pos : neg) = to;
				double ya = dataToY(from), yb = dataToY(to);
				QRectF r(x, std::min(ya, yb), bar_w, std::abs(ya - yb));
				auto [fill, border] = bar_colors(g);
				p.setPen(QPen(border, 1));
				p.setBrush(fill);
				p.drawRect(r);
				if (layout == BarLayout::Fill)
				{
					QString text = QString::number(v, 'f', v < 10 ? 1 : 0) + QStringLiteral("%");
					if (r.height() >= fm.height() + 2 && r.width() >= fm.horizontalAdvance(text) + 4)
					{
						// As on the strongest cells of a heat map: the fills are the saturated group colours.
						p.setPen(pal().customized ? textOver(fill, pal()) : pal().heat_text_high);
						p.drawText(r, Qt::AlignCenter, text);
					}
				}
			}
		}
	}
	// Reference lines, over the bars.
	for (double v : m_bar_reference_lines)
	{
		if (!(v > ylo && v < yhi)) continue;
		p.setPen(QPen(pal().refline, 1.5, Qt::DashLine));
		p.drawLine(QPointF(left, dataToY(v)), QPointF(left + pw, dataToY(v)));
	}
	// Zero line, when the axis goes below 0.
	if (ylo < 0)
	{
		p.setPen(QPen(pal().axis, 1));
		p.drawLine(QPointF(left, base_y), QPointF(left + pw, base_y));
	}
	drawReferences(p, nullptr, &dataToY, left, top, pw, ph);
	unclip(p);

	// Category labels below x-axis
	p.setPen(QPen(pal().axis, 1));
	if (m_x_tick_labels) draw_category_labels(p, fm, m_bar_labels, [&](int i) { return left + bar_area * (i + 0.5); }, bar_area,
	                     bottom + 4 + fm.ascent() + 2, left - m_category_label_margin, left + pw + m_category_label_margin);

	// Legend for the grouped layout, to the right of the plot.
	if (outer_legend)
	{
		p.setFont(legend_font);
		int legend_h = padding + ng * line_h + padding;
		int lx = left + pw + 10;
		int ly = top;
		p.setPen(QPen(pal().grid, 1));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(QRectF(lx, ly, legend_w, legend_h), 3, 3);

		for (int i = 0; i < ng; i++)
		{
			auto [fill, border] = bar_colors(i);
			int ey = ly + padding + i * line_h;
			p.setPen(QPen(border, 1));
			p.setBrush(fill);
			p.drawRect(QRectF(lx + padding, ey + (line_h - swatch) / 2.0, swatch, swatch));
			p.setPen(pal().axis);
			p.drawText(lx + padding + swatch + spacing,
			           ey + (line_h + lfm.ascent() - lfm.descent()) / 2,
			           m_bar_group_labels[i]);
		}
		p.setFont(font);
	}
}


void PlotWidget::renderHeatmap(QPainter &p, int left, int top, int pw, int ph)
{
	// Layout note: this renderer carves a slightly enlarged left margin out
	// of the supplied (left, pw) region so row labels of any reasonable
	// width fit without overlapping the cell grid. The outer plot margins
	// (set by MARGIN_*) already give us the title space at the top and the
	// x-axis label space at the bottom; everything else is computed here.

	int nrows = (int)m_heatmap_y_labels.size();
	int ncols = (int)m_heatmap_x_labels.size();
	if (nrows == 0 || ncols == 0) return;
	if (!m_color_scale || (int)m_heatmap_values.size() < nrows) return;
	for (auto &row : m_heatmap_values)
		if ((int)row.size() < ncols) return;

	int bottom = top + ph;

	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	// Inner left margin: row labels live here. Cap at ~30% of pw so a few
	// long labels don't crowd out the cells.
	int label_w_max = 0;
	for (const auto &lbl : m_heatmap_y_labels)
		label_w_max = std::max(label_w_max, fm.horizontalAdvance(lbl));
	int row_label_w = std::min(label_w_max + 8, std::max(40, pw / 3));

	// Inner bottom margin: x-tick labels live here. The outer x-axis label
	// goes below that, drawn after the grid.
	int x_tick_h = fm.height() + 4;

	int grid_left   = left + row_label_w;
	int grid_top    = top;
	int grid_right  = left + pw;
	int grid_bottom = bottom - x_tick_h;
	int grid_w = grid_right - grid_left;
	int grid_h = grid_bottom - grid_top;
	if (grid_w <= 0 || grid_h <= 0) return;

	double cw = (double)grid_w / ncols;
	// Column labels are rotated if any of them overflows its column.
	int x_label_w = 0;
	for (const auto &lbl : m_heatmap_x_labels)
		x_label_w = std::max(x_label_w, fm.horizontalAdvance(lbl));
	const bool need_rotate = x_label_w > cw - 4;
	// In a faceted plot, rotated labels must stay above the next panel: they take at most half of this one. In a single
	// one, they can go down to the title of the axis.
	int x_label_max = x_label_w;
	if (need_rotate)
	{
		const double diagonal = std::sqrt(0.5);
		const int below = m_facet_render_active ? 0 : MARGIN_BOTTOM - 8 - fm.height();
		const int room = std::min(int(std::ceil((x_label_w + fm.height()) * diagonal)) + 4, ph / 2);
		x_label_max = std::max(0, int((room - 4) / diagonal) - fm.height());
		grid_bottom = bottom - std::max(x_tick_h, room - below);
		grid_h = grid_bottom - grid_top;
	}
	m_color_bar_bottom = std::max(m_color_bar_bottom, grid_bottom);
	double rh = (double)grid_h / nrows;

	// The cells show their values with as many decimals as there is room for: the same in every cell, those of the other
	// panels included. Without room for all of them, none is shown.
	const auto &scale = *m_color_scale;
	int decimals = 1;
	if (scale.kind == ColorScale::Kind::Number)
		decimals = std::max(0, 2 - (int)std::floor(std::log10(scale.hi - scale.lo)));
	auto fits = [&]() {
		auto widest = [&](const std::vector<std::vector<double>> &values) {
			int width = 0;
			for (auto &row : values)
				for (double v : row)
					if (!std::isnan(v)) width = std::max(width, fm.horizontalAdvance(scaleText(v, decimals)));
			return width;
		};
		int width = widest(m_heatmap_values);
		if (m_facet_render_active)
			for (auto &cell : m_facet_cells) width = std::max(width, widest(cell.heatmap_values));
		return width < cw - 4;
	};
	while (decimals > 0 && scale.kind != ColorScale::Kind::Count && !fits()) decimals--;
	const bool show_text = rh >= fm.ascent() && fits();

	// Cells.
	p.setRenderHint(QPainter::Antialiasing, false);
	for (int r = 0; r < nrows; r++)
	{
		for (int c = 0; c < ncols; c++)
		{
			QRectF rect(grid_left + c * cw,
			            grid_top + r * rh,
			            cw, rh);
			const double value = m_heatmap_values[r][c];
			const QColor fill = std::isnan(value) ? pal().background : scaleColor(value);
			p.setPen(QPen(pal().grid, 1));
			p.setBrush(fill);
			p.drawRect(rect);
			if (std::isnan(value) || !show_text) continue;

			p.setPen(textOver(fill, pal()));
			const QString text = scaleText(value, decimals);
			p.drawText(QPointF(rect.center().x() - fm.horizontalAdvance(text) / 2.0,
			                   rect.center().y() + fm.ascent() / 2.0 - 1), text);
		}
	}
	p.setRenderHint(QPainter::Antialiasing, true);

	// Frame around the grid.
	p.setPen(QPen(pal().axis, 1));
	p.setBrush(Qt::NoBrush);
	p.drawRect(grid_left, grid_top, grid_w, grid_h);

	// Y labels (row labels): right-aligned just to the left of the grid.
	p.setPen(pal().axis);
	LabelRow row_labels;
	for (int r = 0; r < nrows; r++)
	{
		if (!row_labels.placeY(grid_top + r * rh + rh / 2.0)) continue;
		QString lbl = m_heatmap_y_labels[r];
		int tw = fm.horizontalAdvance(lbl);
		double cy = grid_top + r * rh + rh / 2.0 + fm.ascent() / 2.0 - 1;
		// Truncate with ellipsis if it would overflow row_label_w.
		if (tw > row_label_w - 6) {
			QString trimmed = fm.elidedText(lbl, Qt::ElideRight, row_label_w - 6);
			tw = fm.horizontalAdvance(trimmed);
			p.drawText(QPointF(grid_left - 4 - tw, cy), trimmed);
		} else {
			p.drawText(QPointF(grid_left - 4 - tw, cy), lbl);
		}
	}

	// X labels (column labels): centred under each column, or rotated.
	// Rotation is all-or-nothing across the row so the ticks line up visually.
	LabelRow column_labels;
	for (int c = 0; c < ncols; c++)
	{
		QString lbl = fm.elidedText(m_heatmap_x_labels[c], Qt::ElideRight, x_label_max);
		// Rotated labels are as far apart as their columns: leave out those that would touch.
		if (need_rotate && !column_labels.place(c * cw, c * cw + fm.ascent() * 1.42)) continue;
		int tw = fm.horizontalAdvance(lbl);
		double cx = grid_left + c * cw + cw / 2.0;
		if (need_rotate) {
			p.save();
			p.translate(cx, grid_bottom + 4);
			p.rotate(-45);
			p.drawText(QPointF(-tw, fm.ascent()), lbl);
			p.restore();
		} else {
			p.drawText(QPointF(cx - tw / 2.0, grid_bottom + fm.ascent() + 2), lbl);
		}
	}

	// Y axis title (rotated, at the far left of the supplied region).
	{
		p.save();
		p.translate(14, top + ph / 2);
		p.rotate(-90);
		int tw = fm.horizontalAdvance(m_y_label);
		p.drawText(-tw / 2, 0, m_y_label);
		p.restore();
	}

	// X axis title (centred under the x ticks).
	{
		int tw = fm.horizontalAdvance(m_x_label);
		// MARGIN_BOTTOM gives us room; place near its bottom.
		p.drawText(grid_left + (grid_w - tw) / 2,
		           bottom + MARGIN_BOTTOM - 4, m_x_label);
	}

	// Title.
	renderTitle(p, left, pw, top);
}


void PlotWidget::renderLinePlot(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_line_curves.empty()) return;

	int bottom = top + ph;

	// Compute global x/y range across all curves.
	double xlo = 1e300, xhi = -1e300;
	double ylo = 0, yhi = -1e300; // y starts at 0 for densities

	for (auto &curve : m_line_curves)
	{
		for (double v : curve.x) { xlo = std::min(xlo, v); xhi = std::max(xhi, v); }
		for (double v : curve.y) { yhi = std::max(yhi, v); }
	}

	if (xhi <= xlo) { xlo -= 1; xhi += 1; }
	if (yhi <= ylo) { yhi = ylo + 1; }

	// Add padding.
	double xrange = xhi - xlo;
	double yrange = yhi - ylo;
	double xpad = xrange * 0.04;
	double ypad = yrange * 0.08;
	xlo -= xpad; xhi += xpad;
	yhi += ypad;
	m_references.cover(true, xlo, xhi);
	m_references.cover(false, ylo, yhi);

	const Axis dataToX = Axis::across(xlo, xhi, left, pw);
	const Axis dataToY = Axis::up(ylo, yhi, top, ph);

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	QFont font = p.font();
	draw_x_axis(p, fm, dataToX, left, top, pw, ph);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph);
	draw_y_name(p, fm, m_y_label, top, ph);

	// Title
	renderTitle(p, left, pw, top);

	// Partition curves into background (highlight = false) and highlight
	// (highlight = true). Backgrounds render first, beneath the highlight
	// layer, so highlight curves remain visible on top of overlays.
	std::vector<int> bg_idx, hl_idx;
	bg_idx.reserve(m_line_curves.size());
	hl_idx.reserve(m_line_curves.size());
	for (int c = 0; c < (int)m_line_curves.size(); c++)
	{
		if (m_line_curves[(size_t)c].highlight)
			hl_idx.push_back(c);
		else
			bg_idx.push_back(c);
	}

	clip_to(p, QRect(left, top, pw, ph));

	// ── Background pass ─────────────────────────────────────────────
	// Posterior-predictive replicate curves: drawn in a single muted blue,
	// thin and translucent, with no fill. Many overlapping replicates form
	// a soft band that the bold observed curve sits on top of.
	if (!bg_idx.empty())
	{
		QColor bg_color = pal().groups[0];   // blue
		bg_color.setAlpha(70);
		QPen bg_pen(bg_color, 1.0, Qt::SolidLine);
		p.setPen(bg_pen);
		p.setBrush(Qt::NoBrush);
		for (int c : bg_idx)
		{
			auto &curve = m_line_curves[(size_t)c];
			if (curve.x.size() < 2) continue;
			for (size_t i = 1; i < curve.x.size(); i++)
				p.drawLine(QPointF(dataToX(curve.x[i-1]), dataToY(curve.y[i-1])),
				           QPointF(dataToX(curve.x[i]),   dataToY(curve.y[i])));
		}
	}

	// ── Highlight pass ──────────────────────────────────────────────
	// Each highlight curve uses a distinct palette colour with translucent
	// fill, matching the original posterior-density appearance.
	for (size_t hi = 0; hi < hl_idx.size(); hi++)
	{
		auto &curve = m_line_curves[(size_t)hl_idx[hi]];
		if (curve.x.size() < 2) continue;

		// When all curves are highlights (e.g. posterior densities), keep
		// per-curve palette colours so the user can distinguish coefficients.
		// When highlights coexist with backgrounds (PPC), just use blue so
		// the focal "y" curve reads as the salient one.
		QColor color = curve.color.isValid() ? fixed_color(curve.color)
		             : bg_idx.empty()
		             ? group_color((int) hi)
		             : pal().emphasis;

		// Translucent fill under the curve.
		if (curve.fill)
		{
			QPainterPath path;
			path.moveTo(dataToX(curve.x[0]), dataToY(0));
			for (size_t i = 0; i < curve.x.size(); i++)
				path.lineTo(dataToX(curve.x[i]), dataToY(curve.y[i]));
			path.lineTo(dataToX(curve.x.back()), dataToY(0));
			path.closeSubpath();

			QColor fill_color = color;
			fill_color.setAlpha(bg_idx.empty() ? 30 : 22);
			p.setPen(Qt::NoPen);
			p.setBrush(fill_color);
			p.drawPath(path);
		}

		// Curve outline.
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(color, curve.dashed ? 1.2 : 2.0, curve.dashed ? Qt::DashLine : Qt::SolidLine));
		for (size_t i = 1; i < curve.x.size(); i++)
			p.drawLine(QPointF(dataToX(curve.x[i-1]), dataToY(curve.y[i-1])),
			           QPointF(dataToX(curve.x[i]),   dataToY(curve.y[i])));
	}

	drawReferences(p, &dataToX, &dataToY, left, top, pw, ph);
	unclip(p);

	// ── Legend ──────────────────────────────────────────────────────
	// When backgrounds exist, the legend collapses to two entries: the
	// observed-curve highlights (named individually) and a single "y_rep"
	// row representing the entire replicate overlay.
	bool show_legend_bg = !bg_idx.empty();
	// Highlight curves with an empty name stay out of the legend; their
	// colour index is kept so that the legend matches the drawing.
	int named_hl = 0;
	for (int c : hl_idx)
		if (!m_line_curves[(size_t)c].name.isEmpty()) named_hl++;
	int legend_entries = named_hl + (show_legend_bg ? 1 : 0);

	if (legend_entries >= 2)
	{
		font.setPixelSize(SMALL_SIZE);
		p.setFont(font);
		QFontMetrics lfm(font);

		int line_w = 18;
		int spacing = 4;
		int padding = 6;
		int line_h = std::max(lfm.height(), 4) + 2;

		int max_label_w = 0;
		for (int c : hl_idx)
			max_label_w = std::max(max_label_w,
			                       lfm.horizontalAdvance(m_line_curves[(size_t)c].name));
		const QString rep_label = QStringLiteral("y_rep");
		if (show_legend_bg)
			max_label_w = std::max(max_label_w, lfm.horizontalAdvance(rep_label));

		int legend_w = padding + line_w + spacing + max_label_w + padding;
		int legend_h = padding + legend_entries * line_h + padding;

		int lx = left + pw - legend_w - 8;
		int ly = top + 8;

		QColor bg = pal().background;
		bg.setAlpha(210);
		p.setPen(QPen(pal().grid, 1));
		p.setBrush(bg);
		p.drawRoundedRect(lx, ly, legend_w, legend_h, 3, 3);

		int row = 0;
		for (size_t hi = 0; hi < hl_idx.size(); hi++)
		{
			auto &curve = m_line_curves[(size_t)hl_idx[hi]];
			if (curve.name.isEmpty()) continue;
			QColor color = curve.color.isValid() ? fixed_color(curve.color)
			             : bg_idx.empty()
			             ? group_color((int) hi)
			             : pal().emphasis;
			int ey = ly + padding + row * line_h;
			int cy = ey + line_h / 2;

			p.setPen(QPen(color, curve.dashed ? 1.2 : 2.0, curve.dashed ? Qt::DashLine : Qt::SolidLine));
			p.drawLine(lx + padding, cy, lx + padding + line_w, cy);
			p.setPen(pal().axis);
			p.drawText(lx + padding + line_w + spacing,
			           ey + (line_h + lfm.ascent() - lfm.descent()) / 2,
			           m_line_curves[(size_t)hl_idx[hi]].name);
			row++;
		}
		if (show_legend_bg)
		{
			QColor bg_color = pal().groups[0];
			bg_color.setAlpha(120);
			int ey = ly + padding + row * line_h;
			int cy = ey + line_h / 2;
			p.setPen(QPen(bg_color, 2.0));
			p.drawLine(lx + padding, cy, lx + padding + line_w, cy);
			p.setPen(pal().axis);
			p.drawText(lx + padding + line_w + spacing,
			           ey + (line_h + lfm.ascent() - lfm.descent()) / 2,
			           rep_label);
		}
	}
}


// ── Posterior-predictive discrete plot ───────────────────────────────
//
// Bars at (x, obs) plus an interval marker at (x, exp_mean) with vertical
// I-bars from exp_lo to exp_hi.  Used for binomial bar plots (two bars at
// {0, 1}) and for Poisson / negative-binomial rootograms (bars at integer
// counts on the √ scale, or at the first value of every group of counts; the
// bars are equally spaced).  When `m_ppc_integer_ticks` is true, the x-axis
// ticks are thinned out when there are many bars.

void PlotWidget::renderPpcDiscrete(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_ppc_points.empty()) return;

	int bottom = top + ph;
	int right  = left + pw;
	int npts = (int)m_ppc_points.size();

	// X range: a half-bar margin on either side of the supplied x positions.
	const double spacing = npts > 1 ? m_ppc_points[1].x - m_ppc_points[0].x : 1.0;
	double xlo = m_ppc_points.front().x - 0.5 * spacing;
	double xhi = m_ppc_points.back().x  + 0.5 * spacing;

	// Y range: 0 to max(obs, exp_hi) with 8% headroom.
	double yhi = 0;
	for (auto &pt : m_ppc_points) {
		yhi = std::max(yhi, pt.obs);
		yhi = std::max(yhi, pt.exp_hi);
	}
	if (yhi <= 0) yhi = 1.0;
	yhi *= 1.08;
	double ylo = 0;
	m_references.cover(true, xlo, xhi);
	m_references.cover(false, ylo, yhi);

	const Axis dataToX = Axis::across(xlo, xhi, left, pw);
	const Axis dataToY = Axis::up(ylo, yhi, top, ph);

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	QFont font = p.font();

	// X ticks: integer ticks for rootograms, supplied positions for bars.
	p.setPen(QPen(pal().axis, 1));
	if (m_ppc_integer_ticks)
	{
		// Sparse tick spacing for crowded rootograms (every k-th bar).
		int step = 1;
		if (npts > 25) step = 5;
		else if (npts > 12) step = 2;

		LabelRow x_labels;
		for (int k = 0; k < npts; k += step) {
			double x = dataToX(m_ppc_points[(size_t) k].x);
			if (x < left - 2 || x > right + 2) continue;
			p.drawLine(QPointF(x, bottom), QPointF(x, bottom + 4));
			QString label = QString::number(m_ppc_points[(size_t) k].x, 'f', 0);
			int lw = fm.horizontalAdvance(label);
			if (x_labels.placeX(x, lw)) p.drawText(int(x) - lw / 2, bottom + 4 + fm.ascent() + 2, label);
		}
	}
	else
	{
		LabelRow x_labels;
		for (auto &pt : m_ppc_points) {
			double x = dataToX(pt.x);
			if (x < left - 2 || x > right + 2) continue;
			p.drawLine(QPointF(x, bottom), QPointF(x, bottom + 4));
			QString label = QString::number((int)std::lround(pt.x));
			int lw = fm.horizontalAdvance(label);
			if (x_labels.placeX(x, lw)) p.drawText(int(x) - lw / 2, bottom + 4 + fm.ascent() + 2, label);
		}
	}
	draw_x_name(p, fm, m_x_label, left, pw, bottom);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph);
	draw_y_name(p, fm, m_y_label, top, ph);

	// Title
	renderTitle(p, left, pw, top);

	// ── Draw observed bars ──────────────────────────────────────────
	clip_to(p, QRect(left, top, pw, ph));

	// Bar half-width: for rootograms with many bins, slim bars; for
	// binomial (2 bars), wider bars.
	double bar_half_w_data = ((npts <= 4) ? 0.32 : 0.42) * spacing;
	double y_zero = dataToY(0);

	for (auto &pt : m_ppc_points)
	{
		if (pt.obs <= 0) continue;
		double cx = dataToX(pt.x);
		double bw_left  = dataToX(pt.x - bar_half_w_data);
		double bw_right = dataToX(pt.x + bar_half_w_data);
		double y_top = dataToY(pt.obs);
		QRectF bar_rect(bw_left, y_top, bw_right - bw_left, y_zero - y_top);

		p.setPen(QPen(pal().bar_border, 1));
		p.setBrush(pal().bar_fill);
		p.drawRect(bar_rect);
		(void)cx; // kept for symmetry with marker pass below
	}

	// ── Draw posterior-predictive intervals ─────────────────────────
	// I-bar at each x: vertical line from exp_lo to exp_hi with short
	// horizontal caps, plus a filled circle marker at exp_mean.
	QColor exp_color = pal().expected;      // distinct from pal().bar_border
	QColor exp_marker = exp_color;
	double cap_half_w_px = 4.0;
	double marker_radius = 3.0;

	// Connecting line through expected medians (rootogram style); for binomial
	// (only 2 points) the line still draws and reads as a slope cue.
	if (npts >= 2)
	{
		QPen line_pen(exp_color, 1.0, Qt::DashLine);
		p.setPen(line_pen);
		p.setBrush(Qt::NoBrush);
		for (int i = 1; i < npts; i++)
		{
			QPointF a(dataToX(m_ppc_points[(size_t)i-1].x),
			          dataToY(m_ppc_points[(size_t)i-1].exp_mean));
			QPointF b(dataToX(m_ppc_points[(size_t)i].x),
			          dataToY(m_ppc_points[(size_t)i].exp_mean));
			p.drawLine(a, b);
		}
	}

	for (auto &pt : m_ppc_points)
	{
		double x = dataToX(pt.x);
		double y_lo = dataToY(pt.exp_lo);
		double y_hi = dataToY(pt.exp_hi);
		double y_md = dataToY(pt.exp_mean);

		// Vertical interval line
		p.setPen(QPen(exp_color, 1.5));
		p.setBrush(Qt::NoBrush);
		p.drawLine(QPointF(x, y_lo), QPointF(x, y_hi));
		// Caps
		p.drawLine(QPointF(x - cap_half_w_px, y_lo), QPointF(x + cap_half_w_px, y_lo));
		p.drawLine(QPointF(x - cap_half_w_px, y_hi), QPointF(x + cap_half_w_px, y_hi));

		// Median marker
		p.setPen(QPen(exp_color, 1.0));
		p.setBrush(exp_marker);
		p.drawEllipse(QPointF(x, y_md), marker_radius, marker_radius);
	}

	drawReferences(p, &dataToX, &dataToY, left, top, pw, ph);
	unclip(p);

	// ── Legend (top-right) ──────────────────────────────────────────
	{
		font.setPixelSize(SMALL_SIZE);
		p.setFont(font);
		QFontMetrics lfm(font);

		const QString obs_label = QStringLiteral("y (observed)");
		const QString rep_label = QStringLiteral("y_rep (5\u201395%)");

		int line_w = 18;
		int spacing = 4;
		int padding = 6;
		int line_h = std::max(lfm.height(), 4) + 2;
		int max_label_w = std::max(lfm.horizontalAdvance(obs_label),
		                            lfm.horizontalAdvance(rep_label));
		int legend_w = padding + line_w + spacing + max_label_w + padding;
		int legend_h = padding + 2 * line_h + padding;

		int lx = left + pw - legend_w - 8;
		int ly = top + 8;

		QColor bg = pal().background;
		bg.setAlpha(210);
		p.setPen(QPen(pal().grid, 1));
		p.setBrush(bg);
		p.drawRoundedRect(lx, ly, legend_w, legend_h, 3, 3);

		// Bar swatch row
		int ey = ly + padding;
		QRectF swatch(lx + padding, ey + line_h / 2 - 4, line_w, 8);
		p.setPen(QPen(pal().bar_border, 1));
		p.setBrush(pal().bar_fill);
		p.drawRect(swatch);
		p.setPen(pal().axis);
		p.drawText(lx + padding + line_w + spacing,
		           ey + (line_h + lfm.ascent() - lfm.descent()) / 2,
		           obs_label);

		// Interval row (I-bar + marker)
		ey += line_h;
		int cy = ey + line_h / 2;
		p.setPen(QPen(exp_color, 1.5));
		int x0 = lx + padding;
		int x1 = lx + padding + line_w;
		int xm = (x0 + x1) / 2;
		p.drawLine(QPointF(xm, cy - 5), QPointF(xm, cy + 5));
		p.drawLine(QPointF(xm - 3, cy - 5), QPointF(xm + 3, cy - 5));
		p.drawLine(QPointF(xm - 3, cy + 5), QPointF(xm + 3, cy + 5));
		p.setPen(QPen(exp_color, 1.0));
		p.setBrush(exp_marker);
		p.drawEllipse(QPointF(xm, cy), 3.0, 3.0);
		p.setPen(pal().axis);
		p.drawText(lx + padding + line_w + spacing,
		           ey + (line_h + lfm.ascent() - lfm.descent()) / 2,
		           rep_label);
	}
}


// ── Effects plot rendering ──────────────────────────────────────────
//
// One or more curves (numeric focal: lines + ribbons; categorical focal:
// connected markers + error bars), each colored from the categorical palette in
// curve order. NaN entries in fit/ci are skipped — they correspond to
// rows of the reference grid that predict() refused (unseen levels,
// missing predictors). Multi-curve plots get a top-right legend keyed
// on EffectsCurve::label.

// Shape-preserving interpolation through the points (Fritsch & Carlson 1980;
// the slopes are those of MATLAB's pchip and of R's
// splinefun(method = "monoH.FC")): a piecewise cubic Hermite curve that goes
// through every point and is monotone between two consecutive points, so it
// never overshoots and its peaks and valleys are at the data points. Points
// are in pixels, with increasing x; a segment whose x does not increase is
// drawn straight. Each segment is sampled every ~3 px of x, a density that
// depends only on x, so two curves with the same x are sampled alike.
static QPolygonF smooth_polyline(const QPolygonF &pts)
{
	const int n = pts.size();
	if (n < 3) return pts;

	std::vector<double> h(size_t(n - 1)), d(size_t(n - 1)), m(size_t(n), 0.0);
	for (int i = 0; i < n - 1; i++)
	{
		h[i] = pts[i + 1].x() - pts[i].x();
		d[i] = (h[i] > 0) ? (pts[i + 1].y() - pts[i].y()) / h[i] : 0.0;
	}
	// Interior slopes: weighted harmonic mean of the neighbouring secants, or 0 at a local extremum.
	for (int i = 1; i < n - 1; i++)
	{
		if (h[i - 1] <= 0 || h[i] <= 0 || d[i - 1] * d[i] <= 0) continue;
		double w1 = 2 * h[i] + h[i - 1], w2 = h[i] + 2 * h[i - 1];
		m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
	}
	// End slopes: three-point estimate, kept from overshooting.
	auto end_slope = [](double h0, double h1, double d0, double d1) {
		if (h0 <= 0 || h1 <= 0) return d0;
		double s = ((2 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
		if (s * d0 <= 0) return 0.0;
		if (d0 * d1 < 0 && std::abs(s) > std::abs(3 * d0)) return 3 * d0;
		return s;
	};
	m[0] = end_slope(h[0], h[1], d[0], d[1]);
	m[n - 1] = end_slope(h[n - 2], h[n - 3], d[n - 2], d[n - 3]);

	QPolygonF out;
	for (int i = 0; i < n - 1; i++)
	{
		out << pts[i];
		if (h[i] <= 0) continue;
		int steps = std::clamp(int(std::ceil(h[i] / 3.0)), 1, 64);
		double y0 = pts[i].y(), y1 = pts[i + 1].y();
		for (int k = 1; k < steps; k++)
		{
			double t = double(k) / steps, t2 = t * t, t3 = t2 * t;
			double y = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * h[i] * m[i]
			         + (-2 * t3 + 3 * t2) * y1 + (t3 - t2) * h[i] * m[i + 1];
			out << QPointF(pts[i].x() + t * h[i], y);
		}
	}
	out << pts[n - 1];
	return out;
}

void PlotWidget::setSmoothCurves(bool smooth)
{
	if (m_eff_smooth == smooth) return;
	m_eff_smooth = smooth;
	m_cache_valid = false;
	update();
}

void PlotWidget::renderEffectsPlot(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_eff_curves.empty() && !m_facet_render_active) return;

	const bool categorical = !m_eff_level_labels.empty();
	const int  ncurves = (int) m_eff_curves.size();

	// Only show a legend when at least one curve carries a label. Single
	// curves with empty labels (the original Phase 2 behaviour) get no
	// legend.
	bool any_label = false;
	for (auto &c : m_eff_curves) if (!c.label.isEmpty()) { any_label = true; break; }

	int bottom = top + ph;
	int right  = left + pw;

	// ── Compute axis ranges across all curves ───────────────────────
	double xlo = 1e300, xhi = -1e300;
	double ylo = 1e300, yhi = -1e300;
	for (auto &c : m_eff_curves)
	{
		if (c.fit.size() != c.x.size()
		    || c.ci_lower.size() != c.x.size()
		    || c.ci_upper.size() != c.x.size())
			continue;

		for (size_t i = 0; i < c.x.size(); i++)
		{
			if (std::isnan(c.fit[i])) continue;
			if (categorical) {
				xlo = std::min(xlo, c.x[i] - 0.5);
				xhi = std::max(xhi, c.x[i] + 0.5);
			} else {
				xlo = std::min(xlo, c.x[i]);
				xhi = std::max(xhi, c.x[i]);
			}
			double lo = std::isnan(c.ci_lower[i]) ? c.fit[i] : c.ci_lower[i];
			double hi = std::isnan(c.ci_upper[i]) ? c.fit[i] : c.ci_upper[i];
			ylo = std::min(ylo, std::min(lo, c.fit[i]));
			yhi = std::max(yhi, std::max(hi, c.fit[i]));
		}
	}
	// Individual tracks count towards the range too.
	size_t ntraces = 0;
	for (auto &c : m_eff_curves)
	{
		for (auto &t : c.traces)
		{
			ntraces++;
			size_t n = std::min(t.x.size(), t.y.size());
			for (size_t i = 0; i < n; i++)
			{
				if (!std::isfinite(t.x[i]) || !std::isfinite(t.y[i])) continue;
				if (!categorical)   // the positions of the levels are those of the curve
				{
					xlo = std::min(xlo, t.x[i]);
					xhi = std::max(xhi, t.x[i]);
				}
				ylo = std::min(ylo, t.y[i]);
				yhi = std::max(yhi, t.y[i]);
			}
		}
	}
	// So do the points and their intervals.
	size_t npoints = 0;   // drawn behind the curves
	bool any_points = false;
	for (auto &c : m_eff_curves)
	{
		auto &pts = c.points;
		if (pts.kind != EffectsPoints::Kind::Statistics) npoints += pts.x.size();
		for (size_t i = 0; i < pts.x.size(); i++)
		{
			if (!std::isfinite(pts.x[i]) || !std::isfinite(pts.y[i])) continue;
			any_points = true;
			// The room of each level is there even without a curve.
			xlo = std::min(xlo, categorical ? std::round(pts.x[i]) - 0.5 : pts.x[i]);
			xhi = std::max(xhi, categorical ? std::round(pts.x[i]) + 0.5 : pts.x[i]);
			ylo = std::min(ylo, pts.y[i]);
			yhi = std::max(yhi, pts.y[i]);
			if (i < pts.lower.size() && std::isfinite(pts.lower[i])) ylo = std::min(ylo, pts.lower[i]);
			if (i < pts.upper.size() && std::isfinite(pts.upper[i])) yhi = std::max(yhi, pts.upper[i]);
		}
	}
	// Curves over tracks or many points are thicker, on a halo, so as not to be lost among them.
	const bool busy = ntraces > 0 || npoints > 0;
	const bool limits_known = m_facet_render_active && m_forced_xrange && m_forced_yrange;
	if ((xlo == 1e300 || ylo == 1e300) && !limits_known) return; // all NaN / empty

	if (xhi <= xlo) { xlo -= 1; xhi += 1; }
	if (yhi <= ylo) { yhi = ylo + 1; }

	double xrange = xhi - xlo;
	double yrange = yhi - ylo;
	double xpad = xrange * 0.04;
	double ypad = yrange * 0.08;
	if (!categorical) { xlo -= xpad; xhi += xpad; }
	ylo -= ypad; yhi += ypad;
	if (!categorical) m_references.cover(true, xlo, xhi);
	m_references.cover(false, ylo, yhi);

	// Forced range overrides honored when set (faceted layout uses these
	// so panels share comparable axes — see renderFacetGrid). Categorical
	// x still computes its own range from the data because the curve x
	// values carry integer focal positions plus a per-curve dodge; the
	// forced range pre-computed by the caller already covers that span.
	if (m_forced_xrange.has_value()) {
		xlo = m_forced_xrange->first;
		xhi = m_forced_xrange->second;
	}
	if (m_forced_yrange.has_value()) {
		ylo = m_forced_yrange->first;
		yhi = m_forced_yrange->second;
	}
	else if (any_points && !m_eff_caption.isEmpty() && ph > 60) {
		// The caption does not cover the points.
		yhi = ylo + (yhi - ylo) * ph / (ph - 14.0);
	}

	const Axis dataToX = Axis::across(xlo, xhi, left, pw, false, categorical ? AxisScale::Linear : m_x_scale);
	const Axis dataToY = Axis::up(ylo, yhi, top, ph, false, m_y_scale);

	// The places that the legend should not hide.
	m_eff_marks.clear();
	if (any_points)
		for (auto &c : m_eff_curves)
		{
			for (size_t i = 0; i < c.points.x.size(); i++)
				m_eff_marks.emplace_back(dataToX(c.points.x[i]), dataToY(c.points.y[i]));
			for (size_t i = 0; i < c.x.size() && i < c.fit.size(); i++)
				m_eff_marks.emplace_back(dataToX(c.x[i]), dataToY(c.fit[i]));
		}

	const QFontMetrics fm = draw_frame(p, left, top, pw, ph);
	QFont font = p.font();

	// ── X axis ──────────────────────────────────────────────────────
	if (categorical)
	{
		// Tick + label per focal level (one entry per integer position).
		for (size_t i = 0; i < m_eff_level_labels.size(); i++) {
			double x = dataToX((double) i);
			p.setPen(QPen(pal().axis, 1));
			p.drawLine(QPointF(x, bottom), QPointF(x, bottom + 4));
		}
		if (m_x_tick_labels) draw_category_labels(p, fm, m_eff_level_labels, [&](int i) { return dataToX(i); }, dataToX(1) - dataToX(0),
		                     bottom + 4 + fm.ascent() + 2, left - m_category_label_margin, right + m_category_label_margin);
	}
	else
		draw_x_axis(p, fm, dataToX, left, top, pw, ph, m_x_tick_labels);
	draw_x_name(p, fm, m_x_label, left, pw, bottom);
	draw_y_axis(p, fm, dataToY, left, top, pw, ph, m_y_tick_labels);
	draw_y_name(p, fm, m_y_label, top, ph);

	// ── Title + caption ─────────────────────────────────────────────
	renderTitle(p, left, pw, top);

	if (!m_eff_caption.isEmpty())
	{
		draw_caption(p, m_eff_caption, left, top, pw);
		p.setFont(font);
	}

	// ── Curves ──────────────────────────────────────────────────────
	clip_to(p, QRect(left, top, pw, ph));

	// With overlapping ribbons we lower the alpha so multiple translucent
	// fills don't stack into opacity. Single-curve uses the original alpha.
	int ribbon_alpha = (ncurves > 1) ? 35 : 50;
	const bool scaled = m_color_scale.has_value();   // the tracks have the colors of the scale
	auto curve_color = [&](int c) {
		if (scaled) return pal().axis;
		const int index = m_eff_curves[(size_t) c].color_index;
		return group_color(index >= 0 ? index : c);
	};
	// Lines through (x, y) data points, in pixels: straight segments, or with a
	// numeric focal, a smooth shape-preserving curve (see setSmoothCurves). The
	// density of the smooth curve depends only on x, so curves sharing their x
	// values (a mean and the bounds of its ribbon) are sampled at the same x.
	auto draw_line = [&](const std::vector<double> &xs, const std::vector<double> &ys, size_t s, size_t e) {
		QPolygonF pts;
		for (size_t k = s; k < e; k++)
			pts << QPointF(dataToX(xs[k]), dataToY(ys[k]));
		return (m_eff_smooth && !categorical) ? smooth_polyline(pts) : pts;
	};

	// Individual tracks first, behind everything else: thin solid lines in the
	// curve's colour, fainter when there are many of them so that the overall
	// shape stays readable. Each track with source rows or a label is recorded
	// for hovering and clicking (see TrackHit).
	bool has_fit = false;
	for (auto &cv : m_eff_curves)
		for (double v : cv.fit)
			if (!std::isnan(v)) { has_fit = true; break; }
	if (ntraces > 0)
	{
		int alpha = ntraces <= 20 ? 140 : ntraces <= 100 ? 90 : ntraces <= 500 ? 55 : 35;
		// Behind a mean curve, the tracks recede further.
		if (has_fit) alpha = alpha * 2 / 3;
		// Colors that blend with one another or with the background cannot be read on the color bar.
		if (scaled) alpha = std::min(255, alpha * 2);
		for (int c = 0; c < ncurves; c++)
		{
			auto &cv = m_eff_curves[(size_t) c];
			QColor full = curve_color(c);
			QColor color = full;
			color.setAlpha(alpha);
			p.setPen(QPen(color, 1.0));
			p.setBrush(Qt::NoBrush);
			for (auto &t : cv.traces)
			{
				if (scaled)
				{
					full = std::isfinite(t.value) ? scaleColor(t.value) : curve_color(c);
					color = full;
					color.setAlpha(alpha);
					p.setPen(QPen(color, 1.2));
				}
				size_t n = std::min(t.x.size(), t.y.size());
				const bool linked = t.source_rows.size() == n;
				bool track_hits = m_collect_hits && (linked || (t.source_rows.empty() && !t.label.isEmpty()));
				TrackHit hit;
				size_t i = 0;
				while (i < n)
				{
					while (i < n && (!std::isfinite(t.x[i]) || !std::isfinite(t.y[i]))) i++;
					size_t s = i;
					while (i < n && std::isfinite(t.x[i]) && std::isfinite(t.y[i])) i++;
					if (i == s) continue;
					QPolygonF line = draw_line(t.x, t.y, s, i);
					if (line.size() >= 2) p.drawPolyline(line);
					else if (!categorical) p.drawPoint(line.front());
					if (categorical)
					{
						// The value at each level: a line may have a single one.
						p.setPen(Qt::NoPen);
						p.setBrush(color);
						for (auto &pt : line) p.drawEllipse(pt, 1.8, 1.8);
						p.setPen(QPen(color, 1.0));
						p.setBrush(Qt::NoBrush);
					}
					if (track_hits)
					{
						hit.lines.push_back(line);
						hit.bounds = hit.bounds.united(line.boundingRect().adjusted(-0.5, -0.5, 0.5, 0.5));
						for (size_t k = s; k < i; k++)
						{
							hit.points.emplace_back(dataToX(t.x[k]), dataToY(t.y[k]));
							if (linked) hit.rows.push_back(t.source_rows[k]);
						}
					}
				}
				if (track_hits && !hit.points.empty())
				{
					hit.color = full;
					hit.label = t.label;
					m_track_hits.push_back(std::move(hit));
				}
			}
		}
	}

	QColor halo = pal().background;
	halo.setAlpha(220);

	auto draw_points = [&](int c) {
		auto &cv = m_eff_curves[(size_t) c];
		auto &pts = cv.points;
		const bool statistics = pts.kind == EffectsPoints::Kind::Statistics;
		const double radius = pts.kind == EffectsPoints::Kind::Data ? POINT_RADIUS : statistics ? 3.5 : 3.0;
		QColor full = curve_color(c), color = full;
		if (pts.kind == EffectsPoints::Kind::Data)
			color.setAlpha(npoints <= 200 ? 150 : npoints <= 1000 ? 100 : npoints <= 5000 ? 60 : 35);
		else if (!statistics)
			color.setAlpha(npoints <= 200 ? 170 : 110);
		for (size_t i = 0; i < pts.x.size(); i++)
		{
			if (!std::isfinite(pts.x[i]) || !std::isfinite(pts.y[i])) continue;
			const QPointF pt(dataToX(pts.x[i]), dataToY(pts.y[i]));
			if (statistics && i < pts.lower.size() && i < pts.upper.size() && std::isfinite(pts.lower[i]) && std::isfinite(pts.upper[i]))
			{
				const double y1 = dataToY(pts.lower[i]), y2 = dataToY(pts.upper[i]), cap = 3.5;
				auto draw_bar = [&]() {
					p.drawLine(QPointF(pt.x(), y1), QPointF(pt.x(), y2));
					p.drawLine(QPointF(pt.x() - cap, y1), QPointF(pt.x() + cap, y1));
					p.drawLine(QPointF(pt.x() - cap, y2), QPointF(pt.x() + cap, y2));
				};
				if (ntraces > 0) {
					p.setPen(QPen(halo, 4.0));
					draw_bar();
				}
				p.setPen(QPen(full, 1.3));
				draw_bar();
			}
			if (statistics)
			{
				p.setPen(pts.hollow ? QPen(full, 1.5) : QPen(halo, 1.0));
				p.setBrush(pts.hollow ? pal().background : full);
			}
			else
			{
				p.setPen(Qt::NoPen);
				p.setBrush(color);
			}
			drawMarker(p, pt.x(), pt.y(), radius, std::max(cv.style_index, 0));
			if (!m_collect_hits) continue;
			if (i < pts.source_rows.size() && pts.source_rows[i] != INVALID_ROW)
				m_hit_targets.push_back({ pt, pts.source_rows[i] });
			else if (i < pts.labels.size() && !pts.labels[i].isEmpty())
			{
				TrackHit hit;
				hit.lines.push_back(QPolygonF() << pt);
				hit.bounds = QRectF(pt.x() - 0.5, pt.y() - 0.5, 1, 1);
				hit.points.push_back(pt);
				hit.color = full;
				hit.label = pts.labels[i];
				m_track_hits.push_back(std::move(hit));
			}
		}
		p.setBrush(Qt::NoBrush);
	};
	for (int c = 0; c < ncurves; c++)
		if (m_eff_curves[(size_t) c].points.kind != EffectsPoints::Kind::Statistics) draw_points(c);

	if (categorical)
	{
		// For categorical focal, also draw a connecting polyline across
		// focal levels for each curve when there are 2+ curves — this is
		// where the by-factor visual makes interaction patterns visible.
		// Single-curve categorical stays as disconnected points + bars.
		bool draw_connectors = (ncurves > 1);

		const double cap_half = 5.0;
		const double r = 3.5;

		for (int c = 0; c < ncurves; c++)
		{
			auto &cv = m_eff_curves[(size_t) c];
			QColor color = curve_color(c);

			// Connector line: through (x, fit), skipping NaN entries.
			if (draw_connectors)
			{
				QPolygonF line;
				for (size_t i = 0; i < cv.x.size(); i++) {
					if (std::isnan(cv.fit[i])) continue;
					line << QPointF(dataToX(cv.x[i]), dataToY(cv.fit[i]));
				}
				if (line.size() >= 2) {
					p.setBrush(Qt::NoBrush);
					// Over tracks, the line is thicker, on a halo.
					if (busy) {
						p.setPen(QPen(halo, 5.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
						p.drawPolyline(line);
					}
					QPen pen(color, 1.5);
					if (busy || cv.style_index >= 0) pen = style_pen(color, busy ? 2.5 : 1.5, cv.style_index);
					p.setPen(pen);
					p.drawPolyline(line);
				}
			}

			// Error bars + markers per point.
			for (size_t i = 0; i < cv.x.size(); i++) {
				if (std::isnan(cv.fit[i])) continue;
				double x  = dataToX(cv.x[i]);
				double yf = dataToY(cv.fit[i]);
				bool have_lo = !std::isnan(cv.ci_lower[i]);
				bool have_hi = !std::isnan(cv.ci_upper[i]);

				if (m_eff_show_ci && have_lo && have_hi) {
					double ylo_px = dataToY(cv.ci_lower[i]);
					double yhi_px = dataToY(cv.ci_upper[i]);
					auto draw_bar = [&]() {
						p.drawLine(QPointF(x, ylo_px), QPointF(x, yhi_px));
						p.drawLine(QPointF(x - cap_half, ylo_px), QPointF(x + cap_half, ylo_px));
						p.drawLine(QPointF(x - cap_half, yhi_px), QPointF(x + cap_half, yhi_px));
					};
					if (busy) {
						p.setPen(QPen(halo, 4.5));
						draw_bar();
					}
					p.setPen(QPen(color, busy ? 2.0 : 1.5));
					draw_bar();
				}
				p.setPen(QPen(color, 1.0));
				p.setBrush(color);
				if (busy) {
					p.setPen(QPen(halo, 1.5));
					drawMarker(p, x, yf, r + 1.0, std::max(cv.style_index, 0));
				}
				else if (cv.style_index >= 0) drawMarker(p, x, yf, r, cv.style_index);
				else p.drawEllipse(QPointF(x, yf), r, r);
				p.setBrush(Qt::NoBrush);
			}
		}
	}
	else
	{
		// Numeric focal: ribbons first (back-to-front in palette order),
		// then lines on top so curve colours stay distinguishable even where
		// ribbons overlap. With m_eff_show_ci == false (e.g. busy conditional
		// plots with many random-effect levels) we draw lines only. Over
		// tracks, the ribbon is more opaque and outlined, or it would be lost
		// among them.
		if (m_eff_show_ci)
		{
			for (int c = 0; c < ncurves; c++)
			{
				auto &cv = m_eff_curves[(size_t) c];
				QColor color = curve_color(c);
				QColor ribbon_color = color;
				ribbon_color.setAlpha(busy ? 2 * ribbon_alpha : ribbon_alpha);
				QColor edge_color = color;
				edge_color.setAlpha(170);

				std::vector<bool> ok(cv.x.size());
				for (size_t i = 0; i < cv.x.size(); i++) {
					ok[i] = !std::isnan(cv.fit[i])
					     && !std::isnan(cv.ci_lower[i])
					     && !std::isnan(cv.ci_upper[i]);
				}

				size_t i = 0;
				while (i < cv.x.size())
				{
					while (i < cv.x.size() && !ok[i]) i++;
					size_t s = i;
					while (i < cv.x.size() && ok[i]) i++;
					size_t e = i;
					if (e - s < 2) continue;

					QPolygonF upper = draw_line(cv.x, cv.ci_upper, s, e);
					QPolygonF lower = draw_line(cv.x, cv.ci_lower, s, e);
					QPolygonF seg = upper;
					for (auto it = lower.crbegin(); it != lower.crend(); ++it)
						seg << *it;

					p.setPen(Qt::NoPen);
					p.setBrush(ribbon_color);
					p.drawPolygon(seg);
					if (busy)
					{
						p.setPen(QPen(edge_color, 1.0));
						p.setBrush(Qt::NoBrush);
						p.drawPolyline(upper);
						p.drawPolyline(lower);
					}
				}
			}
		}

		// Now draw all the lines on top. The line only needs the fit: where
		// an interval is missing (e.g. a mean over a single token in the
		// Trajectory plot), the ribbon has a gap but the line goes on. Over
		// tracks, a halo in the background colour sets the line apart.
		for (int c = 0; c < ncurves; c++)
		{
			auto &cv = m_eff_curves[(size_t) c];
			QColor color = curve_color(c);

			std::vector<bool> ok(cv.x.size());
			for (size_t i = 0; i < cv.x.size(); i++)
				ok[i] = i < cv.fit.size() && !std::isnan(cv.fit[i]);

			size_t i = 0;
			while (i < cv.x.size())
			{
				while (i < cv.x.size() && !ok[i]) i++;
				size_t s = i;
				while (i < cv.x.size() && ok[i]) i++;
				size_t e = i;
				if (e - s < 2) continue;

				QPolygonF line = draw_line(cv.x, cv.fit, s, e);
				p.setBrush(Qt::NoBrush);
				if (busy)
				{
					p.setPen(QPen(halo, 6.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
					p.drawPolyline(line);
					p.setPen(style_pen(color, 3.0, cv.style_index));
				}
				else
				{
					p.setPen(cv.style_index >= 0 ? style_pen(color, 2.0, cv.style_index) : QPen(color, 2.0));
				}
				p.drawPolyline(line);
			}
		}
	}

	for (int c = 0; c < ncurves; c++)
		if (m_eff_curves[(size_t) c].points.kind == EffectsPoints::Kind::Statistics) draw_points(c);

	// Lift the clip set for the curves: in a faceted grid, the next panel's
	// frame, axes and title would otherwise be clipped to this panel.
	drawReferences(p, categorical ? nullptr : &dataToX, &dataToY, left, top, pw, ph);
	unclip(p);

	// ── Legend ──────────────────────────────────────────────────────
	// Suppressed when too many curves to display readably (set by
	// setEffectsPlotData based on curve count). Color-cycling still
	// distinguishes the lines.
	const int legend_top = m_eff_caption.isEmpty() ? top : top + 14;
	if (any_label && m_eff_show_legend && !m_eff_style_labels.empty())
	{
		// Two sections, as in grouped scatter plots. Pushed down by the caption,
		// if any, so that the two do not collide.
		std::swap(m_color_labels, m_eff_color_labels);
		std::swap(m_style_labels, m_eff_style_labels);
		renderStyledLegend(p, left, legend_top, pw, bottom - legend_top, /*markers=*/categorical || any_points);
		std::swap(m_style_labels, m_eff_style_labels);
		std::swap(m_color_labels, m_eff_color_labels);
		p.setFont(font);
	}
	else if (any_label && m_eff_show_legend)
	{
		QFont lfont = plot_font(SMALL_SIZE);
		p.setFont(lfont);
		QFontMetrics lfm(lfont);

		int swatch = 14;
		int spacing = 4;
		int line_h = std::max(lfm.height(), swatch) + 2;
		int padding = 6;

		// One entry for each group, which may have several curves (several measurements in the same panel).
		std::vector<int> entries;
		for (int c = 0; c < ncurves; c++)
			if (std::none_of(entries.begin(), entries.end(), [&](int e) { return m_eff_curves[size_t(e)].label == m_eff_curves[size_t(c)].label; }))
				entries.push_back(c);

		int max_w = 0;
		for (auto &c : m_eff_curves)
			max_w = std::max(max_w, lfm.horizontalAdvance(c.label));

		int legend_w = padding + swatch + spacing + max_w + padding;
		int legend_h = padding + int(entries.size()) * line_h + padding;

		// At the top right inside the plot area (or with points, in the corner that hides the least), with a small inset so
		// that it does not touch the frame, and under the caption if there is one.
		const QPoint corner = legendCorner(left, legend_top, pw, bottom - legend_top, legend_w, legend_h);
		const int lx = corner.x(), ly = corner.y();

		QColor bg = pal().background;
		bg.setAlpha(220);
		p.setPen(QPen(pal().grid, 1));
		p.setBrush(bg);
		p.drawRoundedRect(lx, ly, legend_w, legend_h, 3, 3);

		for (int i = 0; i < int(entries.size()); i++)
		{
			const int c = entries[size_t(i)];
			QColor color = curve_color(c);
			int ey = ly + padding + i * line_h;
			// Short coloured line as the swatch (matches "line + ribbon"
			// rendering for numeric, "connected markers" for categorical).
			int sx = lx + padding;
			int sy = ey + line_h / 2;
			p.setPen(QPen(color, 2.0));
			p.drawLine(QPointF(sx, sy), QPointF(sx + swatch, sy));

			p.setPen(pal().axis);
			p.drawText(sx + swatch + spacing,
			           ey + (line_h + lfm.ascent() - lfm.descent()) / 2,
			           m_eff_curves[(size_t) c].label);
		}
		p.setFont(font);
	}
}


// ── Faceted plot grid ────────────────────────────────────────────────
//
// renderFacetGrid lays out a near-square grid of sub-panels, each driven
// by one of the existing inner renderers (Histogram / BoxPlot / Scatter /
// GroupedScatter / BarChart). The approach is swap-and-restore: for each
// cell we move its data into the matching member fields, set
// m_facet_render_active = true (so renderTitle uses the panel label,
// per-panel legends are suppressed) and m_forced_xrange / m_forced_yrange
// (so axes are shared across panels), invoke the inner renderer with the
// sub-rectangle, then move the data back. The grid-level title, the shared
// X/Y axis labels, and the legend are drawn once around the cell loop.

namespace {

// Choose a grid layout for n panels.
// - Default (override_ncols == 0): near-square, capped at 4 columns so
//   panels stay readable. A 9-panel grid becomes 3x3; a 16-panel grid
//   becomes 4x4; a 20-panel grid becomes 4 cols × 5 rows (without the
//   cap it would be ceil(sqrt(20))=5 cols, narrower panels).
// - Explicit override (override_ncols > 0): used as-is, clamped to n.
//   The user can request 1 column for tall stacks or wider grids than
//   the default cap if their plot area is wide enough.
inline void facet_layout(int n, int &ncols, int &nrows, int override_ncols)
{
	if (n <= 0) { ncols = 1; nrows = 1; return; }
	if (override_ncols > 0) {
		ncols = std::min(override_ncols, n);
	} else {
		ncols = (int)std::ceil(std::sqrt((double)n));
		if (ncols > 4) ncols = 4;
	}
	if (ncols < 1) ncols = 1;
	nrows = (int)std::ceil((double)n / ncols);
}

} // anonymous namespace

std::optional<std::pair<double, double>> PlotWidget::cellRange(const FacetCell &cell, bool vertical) const
{
	auto range = vertical ? cell.y_range : cell.x_range;
	// The limits chosen by the user are kept.
	const auto [numeric_x, numeric_y] = numericAxes();
	if (range && (vertical ? numeric_y && !m_user_yrange : numeric_x && !m_user_xrange))
		m_references.restrictedTo(numeric_x, numeric_y).cover(!vertical, range->first, range->second);
	return range;
}

void PlotWidget::renderFacetGrid(QPainter &p, int left, int top, int pw, int ph)
{
	if (m_facet_cells.empty()) return;

	int n = (int)m_facet_cells.size();
	int ncols = 1, nrows = 1;
	const bool table = m_facet_columns > 0;   // of panels, whose rows and columns have labels
	facet_layout(n, ncols, nrows, table ? m_facet_columns : m_facet_ncols_override);
	// The title above each panel, or above the first row only.
	const int first_header = (!table || !m_facet_column_labels.empty()) ? FACET_HEADER_HEIGHT : 0;
	const int other_header = table ? 0 : FACET_HEADER_HEIGHT;

	// The title and the axis labels are shared by the panels and drawn once, in the margins of the plot, where a plot
	// with one panel has them. The legend (if any) lives in the top-right corner of the grid area and is drawn last.
	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	// Compute the legend strip width upfront so the panel grid can be shrunk
	// to make room — otherwise the legend overlaps the rightmost panels.
	// The legend is right-anchored in its own column with a small gap.
	const auto *legend_label_list = facetLegendLabels();
	bool has_legend = legend_label_list && !legend_label_list->empty();
	int LEGEND_STRIP_W = 0;
	int legend_swatch = 10;
	int legend_spacing = 4;
	int legend_padding = 6;
	int legend_outer_margin = 8;  // gap between panels and legend strip
	if (has_legend) {
		int max_lbl = 0;
		for (auto &lbl : *legend_label_list)
			max_lbl = std::max(max_lbl, fm.horizontalAdvance(lbl));
		int content_w = legend_swatch + legend_spacing + max_lbl;
		// The levels of Style, in a second section under the groups.
		if (m_facet_inner_mode == FacetInnerMode::GroupedScatter || m_facet_inner_mode == FacetInnerMode::EffectsPlot)
			for (auto &lbl : m_facet_style_labels)
				content_w = std::max(content_w, STYLE_SAMPLE_WIDTH + legend_spacing + fm.horizontalAdvance(lbl));
		LEGEND_STRIP_W = legend_outer_margin + legend_padding + content_w + legend_padding;
	}
	const int row_label_w = (table && !m_facet_row_labels.empty()) ? FACET_HEADER_HEIGHT : 0;   // on the right of the panels

	// Outer title.
	if (!m_title.isEmpty())
	{
		QFont tf = plot_font(TITLE_SIZE, true);
		p.setFont(tf);
		p.setPen(QPen(pal().axis, 1));
		QFontMetrics tfm(tf);
		// Centred over the panels rather than over the panels and the legend, but always within the plot.
		const int x_min = left - MARGIN_LEFT + 4 + letterWidth(), x_max = left + pw + m_color_bar_space + MARGIN_RIGHT - 4;
		const QString title = tfm.elidedText(m_title, Qt::ElideRight, x_max - x_min);
		const int tw = tfm.horizontalAdvance(title);
		const int x = left + (pw - LEGEND_STRIP_W - tw) / 2;
		p.drawText(std::max(x_min, std::min(x, x_max - tw)), top - 4, title);
		p.setFont(font);
	}

	// Shared axis labels.
	p.setPen(QPen(pal().axis, 1));
	if (!m_x_label.isEmpty())
	{
		int tw = fm.horizontalAdvance(m_x_label);
		int label_box_w = pw - LEGEND_STRIP_W;
		p.drawText(left + (label_box_w - tw) / 2, top + ph + MARGIN_BOTTOM - 4, m_x_label);
	}
	if (!m_y_label.isEmpty())
	{
		p.save();
		p.translate(left - MARGIN_LEFT + 14, top + ph / 2);
		p.rotate(-90);
		int tw = fm.horizontalAdvance(m_y_label);
		p.drawText(-tw / 2, 0, m_y_label);
		p.restore();
	}

	// Save state we'll mutate during the inner pass.
	QString saved_x_label = m_x_label;
	QString saved_y_label = m_y_label;
	QString saved_title = m_title;
	bool saved_reverse_x = m_reverse_x;
	bool saved_reverse_y = m_reverse_y;

	// In the inner pass, the global X/Y labels and title are suppressed
	// because we already drew them above; the renderer's per-panel title is
	// the facet level.
	m_x_label.clear();
	m_y_label.clear();
	m_title.clear();

	// Layout of the panels. Each has its title above it and its tick labels outside its frame: under it, and on its
	// left, where those of the first column have the margin of the plot. The gaps between the panels make room for them.
	const bool heatmap = (m_facet_inner_mode == FacetInnerMode::Heatmap);   // its labels are inside the panel
	int tick_h = 4, col_gap = 8, lead = 0;
	if (!heatmap)
	{
		const bool counts = m_facet_inner_mode == FacetInnerMode::Histogram && m_hist_bars;
		const bool long_labels = counts || m_facet_inner_mode == FacetInnerMode::BarChart;
		// The width of the tick labels of the panels, those of the widest one.
		auto label_width = [&](bool vertical) {
			int widest = 0;
			if (vertical && m_facet_inner_mode == FacetInnerMode::Ridges)
			{
				// The names of the rows.
				for (auto &cell : m_facet_cells)
					widest = std::max(widest, ridgeLabelWidth(fm, cell.categories.empty() ? m_facet_ridge_levels : cell.categories,
					                                          std::max(30, (table ? pw : pw / ncols) / 3)));
				m_ridge_label_width = widest;
				return widest;
			}
			for (auto &cell : m_facet_cells)
			{
				const auto range = cellRange(cell, vertical);
				if (!range) return fm.horizontalAdvance(QStringLiteral("-0.0000"));
				Axis axis = Axis::up(range->first, range->second, 0, 100, false, vertical ? m_y_scale : m_x_scale);
				if (vertical && long_labels) axis.format = Axis::Format::Long;
				widest = std::max(widest, axis.labelWidth([&fm](const QString &label) { return fm.horizontalAdvance(label); }));
			}
			return widest;
		};
		const int y_w = 6 + label_width(true);
		tick_h = 6 + fm.height();
		col_gap = y_w + 8;
		if (table)
		{
			// Only the first column and the last row have tick labels.
			tick_h = 10;
			col_gap = 10;
		}
		// The label of the last tick of a panel may stick out as much as the first one of the next panel.
		const bool categories = (m_facet_inner_mode == FacetInnerMode::BoxPlot || m_facet_inner_mode == FacetInnerMode::BarChart
		                         || (m_facet_inner_mode == FacetInnerMode::EffectsPlot && !m_facet_eff_level_labels.empty()));
		if (!categories)
			col_gap = std::max(col_gap, 6 + label_width(false));
		lead = std::max(0, y_w + 14 + fm.descent() + 2 - MARGIN_LEFT);
	}
	m_category_label_margin = col_gap / 2.0 - 2;
	const double panel_w = std::max(10.0, double(pw - LEGEND_STRIP_W - row_label_w - lead - (ncols - 1) * col_gap) / ncols);
	const double panel_h = std::max(10.0, double(ph - first_header - (nrows - 1) * (other_header + tick_h)) / nrows);
	auto panel_top = [&](int row) {
		return top + first_header + (int) std::round(row * (panel_h + other_header + tick_h));
	};

	if (table)
	{
		// The labels of the columns and of the rows, and the names of the Y axes.
		QFont bold = font;
		bold.setBold(true);
		p.setFont(bold);
		p.setPen(QPen(pal().axis, 1));
		const QFontMetrics bfm(bold);
		for (int col = 0; col < ncols && col < (int) m_facet_column_labels.size(); col++)
		{
			const QString text = bfm.elidedText(m_facet_column_labels[size_t(col)], Qt::ElideRight, int(panel_w + col_gap) - 4);
			const double centre = left + lead + col * (panel_w + col_gap) + panel_w / 2;
			p.drawText(int(centre) - bfm.horizontalAdvance(text) / 2, top + first_header - 4, text);
		}
		for (int row = 0; row < nrows && row < (int) m_facet_row_labels.size(); row++)
		{
			const QString text = bfm.elidedText(m_facet_row_labels[size_t(row)], Qt::ElideRight, int(panel_h));
			p.save();
			p.translate(left + pw - LEGEND_STRIP_W - row_label_w + 6, panel_top(row) + panel_h / 2);
			p.rotate(90);
			p.drawText(-bfm.horizontalAdvance(text) / 2, 0, text);
			p.restore();
		}
		p.setFont(font);
		for (int row = 0; row < nrows && row < (int) m_facet_row_names.size(); row++)
			draw_y_name(p, fm, fm.elidedText(m_facet_row_names[size_t(row)], Qt::ElideRight, int(panel_h)), panel_top(row),
			            int(panel_h), left - MARGIN_LEFT + 14);
	}

	m_facet_render_active = true;
	bool has_points = false;   // effects plot: whether its styles are also those of points

	// Inner-pass: for each cell, move data into the matching member fields,
	// call the right inner renderer, then move it back. std::swap is move-
	// only on vectors so this is allocation-free.
	for (int i = 0; i < n; i++)
	{
		FacetCell &cell = m_facet_cells[i];
		int row = i / ncols;
		int col = i % ncols;

		int cell_left = left + lead + (int)std::round(col * (panel_w + col_gap));
		int cell_pw   = (int)std::round(panel_w);
		int inner_top = panel_top(row);
		int inner_ph  = (int)std::round(panel_h);

		m_facet_panel_title = table ? QString() : cell.label;
		m_forced_xrange = cellRange(cell, false);
		m_forced_yrange = cellRange(cell, true);
		m_x_tick_labels = !table || row == nrows - 1;
		m_y_tick_labels = !table || col == 0;

		switch (m_facet_inner_mode)
		{
		case FacetInnerMode::Histogram:
		{
			std::swap(m_bins, cell.bins);
			std::swap(m_hist_group_labels,
			          /* per-grid labels populated by caller */ m_facet_hist_group_labels);
			// Per-cell density overlay(s) — built by the caller in
			// analysis_view's facet path, one curve per group (or one
			// total for ungrouped histograms). Swapping preserves the
			// curves between cells.
			std::swap(m_density_curves, cell.density_curves);
			bool saved_show_density = m_show_density;
			m_show_density = !m_density_curves.empty();
			renderHistogram(p, cell_left, inner_top, cell_pw, inner_ph);
			m_show_density = saved_show_density;
			std::swap(m_density_curves, cell.density_curves);
			std::swap(m_hist_group_labels, m_facet_hist_group_labels);
			std::swap(m_bins, cell.bins);
			break;
		}
		case FacetInnerMode::Ridges:
			std::swap(m_ridges, cell.ridges);
			m_ridge_rows = cell.categories.empty() ? m_facet_ridge_levels : cell.categories;
			renderRidges(p, cell_left, inner_top, cell_pw, inner_ph);
			m_ridge_rows.clear();
			std::swap(m_ridges, cell.ridges);
			break;
		case FacetInnerMode::BoxPlot:
		{
			std::swap(m_boxes, cell.boxes);
			std::swap(m_box_secondary_labels, m_facet_box_secondary_labels);
			auto &categories = cell.categories.empty() ? m_facet_box_categories : cell.categories;
			const auto all_categories = m_facet_box_categories;
			m_facet_box_categories = categories;
			renderBoxPlot(p, cell_left, inner_top, cell_pw, inner_ph);
			m_facet_box_categories = all_categories;
			std::swap(m_box_secondary_labels, m_facet_box_secondary_labels);
			std::swap(m_boxes, cell.boxes);
			break;
		}
		case FacetInnerMode::Scatter:
		{
			std::swap(m_x, cell.x);
			std::swap(m_y, cell.y);
			std::swap(m_point_labels, cell.point_labels);
			std::swap(m_source_rows, cell.source_rows);
			std::swap(m_point_values, cell.point_values);
			std::swap(m_loess_single, cell.loess);
			std::swap(m_loess_single_done, cell.loess_done);
			std::swap(m_contours, cell.contours);
			m_reverse_x = saved_reverse_x;
			m_reverse_y = saved_reverse_y;
			m_show_regression = cell.show_regression;
			m_reg_intercept = cell.reg_intercept;
			m_reg_slope = cell.reg_slope;
			m_reg_r2 = cell.reg_r2;
			m_use_labels = !m_point_labels.empty();
			renderScatter(p, cell_left, inner_top, cell_pw, inner_ph, 0, 0, 0, 0);
			std::swap(m_contours, cell.contours);
			std::swap(m_loess_single_done, cell.loess_done);
			std::swap(m_loess_single, cell.loess);
			std::swap(m_point_values, cell.point_values);
			std::swap(m_source_rows, cell.source_rows);
			std::swap(m_point_labels, cell.point_labels);
			std::swap(m_y, cell.y);
			std::swap(m_x, cell.x);
			m_show_regression = false;
			m_use_labels = false;
			break;
		}
		case FacetInnerMode::GroupedScatter:
		{
			std::swap(m_group_data, cell.group_data);
			std::swap(m_color_labels, m_facet_color_labels);
			std::swap(m_style_labels, m_facet_style_labels);
			m_reverse_x = saved_reverse_x;
			m_reverse_y = saved_reverse_y;
			renderGroupedScatter(p, cell_left, inner_top, cell_pw, inner_ph);
			std::swap(m_style_labels, m_facet_style_labels);
			std::swap(m_color_labels, m_facet_color_labels);
			std::swap(m_group_data, cell.group_data);
			break;
		}
		case FacetInnerMode::BarChart:
		{
			std::swap(m_bar_labels, cell.bar_labels);
			std::swap(m_bar_counts, cell.bar_counts);
			std::swap(m_bar_grouped_counts, cell.bar_grouped_counts);
			std::swap(m_bar_values, cell.bar_values);
			std::swap(m_bar_err_lo, cell.bar_err_lo);
			std::swap(m_bar_err_hi, cell.bar_err_hi);
			std::swap(m_bar_group_labels, m_facet_bar_group_labels);
			renderBarChart(p, cell_left, inner_top, cell_pw, inner_ph);
			std::swap(m_bar_group_labels, m_facet_bar_group_labels);
			std::swap(m_bar_err_hi, cell.bar_err_hi);
			std::swap(m_bar_err_lo, cell.bar_err_lo);
			std::swap(m_bar_values, cell.bar_values);
			std::swap(m_bar_grouped_counts, cell.bar_grouped_counts);
			std::swap(m_bar_counts, cell.bar_counts);
			std::swap(m_bar_labels, cell.bar_labels);
			break;
		}
		case FacetInnerMode::Heatmap:
		{
			// Heatmap swaps mirror the other modes: move per-cell values
			// into m_heatmap_values and the shared X/Y labels into
			// m_heatmap_x/y_labels for the duration of the inner call.
			std::swap(m_heatmap_values, cell.heatmap_values);
			std::swap(m_heatmap_x_labels, m_facet_heatmap_x_labels);
			std::swap(m_heatmap_y_labels, m_facet_heatmap_y_labels);
			renderHeatmap(p, cell_left, inner_top, cell_pw, inner_ph);
			std::swap(m_heatmap_y_labels, m_facet_heatmap_y_labels);
			std::swap(m_heatmap_x_labels, m_facet_heatmap_x_labels);
			std::swap(m_heatmap_values, cell.heatmap_values);
			break;
		}
		case FacetInnerMode::EffectsPlot:
		{
			for (auto &curve : cell.eff_curves) has_points = has_points || !curve.points.x.empty();
			// EffectsPlot uses categorical focal positions (one per X
			// level) shared across panels via m_facet_eff_level_labels,
			// so cells align column-by-column. Curve labels (per-Group
			// legend) live in m_facet_eff_curve_labels and are surfaced
			// via the standard grid-level color-swatch legend.
			std::swap(m_eff_curves, cell.eff_curves);
			auto &categories = cell.categories.empty() ? m_facet_eff_level_labels : cell.categories;
			std::swap(m_eff_level_labels, categories);
			QString saved_caption = m_eff_caption;
			bool saved_show_legend = m_eff_show_legend;
			// Suppress per-panel caption (would repeat across panels) and
			// per-panel legend (the grid-level legend covers it).
			m_eff_caption.clear();
			m_eff_show_legend = false;
			renderEffectsPlot(p, cell_left, inner_top, cell_pw, inner_ph);
			m_eff_show_legend = saved_show_legend;
			m_eff_caption = saved_caption;
			std::swap(m_eff_level_labels, categories);
			std::swap(m_eff_curves, cell.eff_curves);
			break;
		}
		}
	}

	// Restore state. m_forced_xrange / m_forced_yrange go back to the
	// user's persistent override (if any), not nullopt — otherwise a
	// subsequent non-facet draw would lose the user's setting.
	m_facet_render_active = false;
	m_facet_panel_title.clear();
	m_x_tick_labels = m_y_tick_labels = true;
	m_category_label_margin = 1e9;
	m_forced_xrange = m_user_xrange;
	m_forced_yrange = m_user_yrange;
	m_x_label = saved_x_label;
	m_y_label = saved_y_label;
	m_title = saved_title;
	m_reverse_x = saved_reverse_x;
	m_reverse_y = saved_reverse_y;

	// Grid-level legend (drawn once after all panels). Picks the legend
	// labels matching the inner mode; pure single-series modes have no
	// legend. The levels of Style, if any, follow the groups under a line.
	auto draw_legend = [&](const std::vector<QString> &labels, bool filled_rect,
	                       const std::vector<QString> &styles = {}) {
		if (labels.empty()) return;
		int swatch = legend_swatch;
		int spacing = legend_spacing;
		int line_h = std::max(fm.height(), swatch) + 4;
		int padding = legend_padding;
		int nlevels = (int)labels.size();

		// Anchor the legend in the reserved right strip. Top edge aligns
		// with the panels; vertically centered would also work but
		// top-aligned matches ggplot's default and stays predictable when
		// there are many levels.
		int lx = left + pw - LEGEND_STRIP_W + legend_outer_margin;
		int ly = top + 4;

		for (int i = 0; i < nlevels; i++)
		{
			QColor c0 = group_color(i);
			int ey = ly + padding + i * line_h;
			if (filled_rect) {
				QColor fill = c0; fill.setAlpha(110);
				p.setPen(QPen(c0, 1));
				p.setBrush(fill);
			} else {
				p.setPen(Qt::NoPen);
				p.setBrush(c0);
			}
			p.drawRect(QRectF(lx + padding, ey + (line_h - swatch) / 2.0, swatch, swatch));
			p.setPen(pal().axis);
			p.drawText(lx + padding + swatch + spacing,
			           ey + (line_h + fm.ascent() - fm.descent()) / 2,
			           labels[i]);
		}

		if (styles.empty()) return;
		const int sep_h = 8;
		int sy = ly + padding + nlevels * line_h;
		p.setPen(QPen(pal().grid, 1));
		p.drawLine(lx + padding, sy + sep_h / 2, left + pw - padding, sy + sep_h / 2);
		for (int i = 0; i < (int)styles.size(); i++)
		{
			int ey = sy + sep_h + i * line_h;
			drawStyleSample(p, lx + padding, ey + line_h / 2, STYLE_SAMPLE_WIDTH, i,
			                m_facet_inner_mode == FacetInnerMode::GroupedScatter ? !m_paths
			                : m_facet_inner_mode != FacetInnerMode::EffectsPlot || !m_facet_eff_level_labels.empty() || has_points);
			p.setPen(pal().axis);
			p.drawText(lx + padding + STYLE_SAMPLE_WIDTH + spacing,
			           ey + (line_h + fm.ascent() - fm.descent()) / 2,
			           styles[i]);
		}
	};

	switch (m_facet_inner_mode)
	{
	case FacetInnerMode::Histogram:
		draw_legend(m_facet_hist_group_labels, true);
		break;
	case FacetInnerMode::BoxPlot:
		draw_legend(m_facet_box_secondary_labels, false);
		break;
	case FacetInnerMode::BarChart:
		draw_legend(m_facet_bar_group_labels, false);
		break;
	case FacetInnerMode::GroupedScatter:
		draw_legend(m_facet_color_labels, false, m_facet_style_labels);
		break;
	case FacetInnerMode::EffectsPlot:
		draw_legend(m_facet_eff_curve_labels, false, m_facet_style_labels);
		break;
	case FacetInnerMode::Scatter:
	case FacetInnerMode::Ridges:
	case FacetInnerMode::Heatmap:
		break;  // no groups: at most a color bar (see renderPlot)
	}
}


// ── Surface plot ─────────────────────────────────────────────────────

void PlotWidget::renderSurface(QPainter &p, int left, int top, int pw, int ph)
{
	const size_t nx = m_surf_x.size(), ny = m_surf_y.size();
	if (nx < 2 || ny < 2 || m_surf_panels.empty()) return;

	// ── Shared colour scale and contour levels ──────────────────────
	double zlo = 1e300, zhi = -1e300;
	for (auto &panel : m_surf_panels)
	{
		for (double v : panel.z)
		{
			if (std::isnan(v)) continue;
			zlo = std::min(zlo, v);
			zhi = std::max(zhi, v);
		}
	}
	if (zlo > zhi) return;   // all NaN
	if (zhi <= zlo) { zlo -= 0.5; zhi += 0.5; }
	double zrange = zhi - zlo;
	double ztick = niceTick(zrange);
	if (zrange / ztick < 6) ztick /= 2;   // ~6–12 contour levels
	std::vector<double> levels;
	for (double v = std::ceil(zlo / ztick) * ztick; v < zhi; v += ztick)
	{
		if (std::abs(v) < ztick * 1e-9) v = 0;
		if (v > zlo) levels.push_back(v);
	}

	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
	QFontMetrics fm(font);

	// ── Colour bar geometry (right of the panels) ───────────────────
	int bar_w = 14;
	int colorbar_space = 0;
	int tick_label_w = 0;
	if (m_surf_show_colorbar)
	{
		for (double v : levels) tick_label_w = std::max(tick_label_w, fm.horizontalAdvance(QString::number(v, 'g', 4)));
		colorbar_space = 12 + bar_w + 4 + tick_label_w + 6 + fm.height();
	}
	int area_w = pw - colorbar_space;
	if (area_w < 60) area_w = pw;   // too narrow: give up the colour bar
	bool draw_colorbar = m_surf_show_colorbar && area_w < pw;

	// ── Caption and title ───────────────────────────────────────────
	renderTitle(p, left, pw, top);
	int caption_h = 0;
	if (!m_eff_caption.isEmpty())
	{
		QFont capFont = plot_font(SMALL_SIZE);
		capFont.setItalic(true);
		p.setFont(capFont);
		p.setPen(pal().muted);
		QFontMetrics cfm(capFont);
		int cw = cfm.horizontalAdvance(m_eff_caption);
		p.drawText(left + (area_w - cw) / 2, top + cfm.ascent() + 2, m_eff_caption);
		caption_h = cfm.height() + 6;
		p.setFont(font);
	}

	// ── Panel grid ──────────────────────────────────────────────────
	int npanels = (int) m_surf_panels.size();
	int ncols, nrows;
	facet_layout(npanels, ncols, nrows, 0);
	bool labelled = npanels > 1;
	int label_h = labelled ? fm.height() + 2 : 0;
	int gap_x = (ncols > 1) ? 52 : 0;            // room for the next panel's y tick labels
	int gap_y = (nrows > 1) ? fm.height() + 14 : 0;  // room for this panel's x tick labels
	int grid_top = top + caption_h;
	int grid_h = (top + ph) - grid_top;
	int cell_w = (area_w - (ncols - 1) * gap_x) / ncols;
	int cell_h = (grid_h - (nrows - 1) * gap_y) / nrows - label_h;
	if (cell_w < 20 || cell_h < 20) return;

	const double xlo = m_surf_x.front(), xhi = m_surf_x.back();
	const double ylo = m_surf_y.front(), yhi = m_surf_y.back();

	for (int k = 0; k < npanels; k++)
	{
		auto &panel = m_surf_panels[(size_t) k];
		int col = k % ncols, row = k / ncols;
		int cl = left + col * (cell_w + gap_x);
		int ct = grid_top + row * (cell_h + label_h + gap_y) + label_h;
		int cr = cl + cell_w, cb = ct + cell_h;
		Axis toX = Axis::across(xlo, xhi, cl, cell_w);
		Axis toY = Axis::up(ylo, yhi, ct, cell_h);
		toX.inclusive = toY.inclusive = true;

		if (labelled)
		{
			QFont lf = font;
			lf.setBold(true);
			p.setFont(lf);
			p.setPen(pal().axis);
			QFontMetrics lfm(lf);
			int lw = lfm.horizontalAdvance(panel.label);
			p.drawText(cl + (cell_w - lw) / 2, ct - 4, panel.label);
			p.setFont(font);
		}

		// Filled colour map: one pixel per grid point, drawn smoothly
		// interpolated over a rectangle extended by half a grid step on each
		// side, so that pixel centres fall on the grid points.
		if (panel.z.size() == nx * ny)
		{
			QImage img((int) nx, (int) ny, QImage::Format_ARGB32);
			for (size_t j = 0; j < ny; j++)
			{
				for (size_t i = 0; i < nx; i++)
				{
					double v = panel.z[j * nx + i];
					QColor c = std::isnan(v) ? QColor::fromRgba(0) : viridis((v - zlo) / (zhi - zlo));
					img.setPixelColor((int) i, (int) (ny - 1 - j), c);
				}
			}
			double hx = 0.5 * cell_w / (double) (nx - 1), hy = 0.5 * cell_h / (double) (ny - 1);
			p.save();
			clip_to(p, QRect(cl, ct, cell_w, cell_h));
			p.setRenderHint(QPainter::SmoothPixmapTransform, true);
			p.drawImage(QRectF(cl - hx, ct - hy, cell_w + 2 * hx, cell_h + 2 * hy), img);

			// Contour lines.
			p.setPen(QPen(pal().contour, 0.9));
			for (double level : levels)
				for (auto &sgm : eda::contour_segments(m_surf_x, m_surf_y, panel.z, level))
					p.drawLine(QPointF(toX(sgm.x1), toY(sgm.y1)), QPointF(toX(sgm.x2), toY(sgm.y2)));

			// Observed data: small dots, where the surface is backed by data.
			size_t nd = std::min(panel.data_x.size(), panel.data_y.size());
			if (nd > 0)
			{
				double r = nd > 2000 ? 1.0 : 1.6;
				p.setPen(Qt::NoPen);
				{
					QColor dot = pal().data_dot;
					dot.setAlpha(nd > 2000 ? 110 : 150);
					p.setBrush(dot);
				}
				for (size_t d = 0; d < nd; d++)
				{
					if (std::isnan(panel.data_x[d]) || std::isnan(panel.data_y[d])) continue;
					p.drawEllipse(QPointF(toX(panel.data_x[d]), toY(panel.data_y[d])), r, r);
				}
				p.setBrush(Qt::NoBrush);
			}
			drawReferences(p, &toX, &toY, cl, ct, cell_w, cell_h);
			p.restore();
		}

		// Frame and ticks.
		p.setPen(QPen(pal().axis, 1));
		p.setBrush(Qt::NoBrush);
		p.drawRect(cl, ct, cell_w, cell_h);
		for (auto &tick : toX.ticks())
		{
			const double x = toX(tick.value);
			if (x < cl - 1 || x > cr + 1) continue;
			p.drawLine(QPointF(x, cb), QPointF(x, cb + 4));
			p.drawText(int(x) - fm.horizontalAdvance(tick.label) / 2, cb + 4 + fm.ascent() + 2, tick.label);
		}
		for (auto &tick : toY.ticks())
		{
			const double y = toY(tick.value);
			if (y < ct - 1 || y > cb + 1) continue;
			p.drawLine(QPointF(cl - 4, y), QPointF(cl, y));
			p.drawText(cl - 6 - fm.horizontalAdvance(tick.label), int(y) + fm.ascent() / 2 - 1, tick.label);
		}
	}

	// ── Axis titles (shared) ────────────────────────────────────────
	p.setPen(pal().axis);
	{
		int tw = fm.horizontalAdvance(m_x_label);
		p.drawText(left + (area_w - tw) / 2, top + ph + MARGIN_BOTTOM - 4, m_x_label);
	}
	{
		p.save(); p.translate(14, grid_top + grid_h / 2); p.rotate(-90);
		int tw = fm.horizontalAdvance(m_y_label);
		p.drawText(-tw / 2, 0, m_y_label);
		p.restore();
	}

	// ── Colour bar ──────────────────────────────────────────────────
	if (draw_colorbar)
	{
		int bx = left + area_w + 12;
		int bt = grid_top + label_h, bb = top + ph;
		int bh = bb - bt;
		if (bh > 20)
		{
			draw_color_bar(p, QRect(bx, bt, bar_w, bh), viridis);
			// Ticks at the contour levels (every other one if crowded).
			int step = (levels.size() > 1 && bh / (int) levels.size() < fm.height()) ? 2 : 1;
			for (size_t i = 0; i < levels.size(); i += (size_t) step)
			{
				double y = bb - (levels[i] - zlo) / (zhi - zlo) * bh;
				p.drawLine(QPointF(bx + bar_w, y), QPointF(bx + bar_w + 3, y));
				p.drawText(bx + bar_w + 5, int(y) + fm.ascent() / 2 - 1, QString::number(levels[i], 'g', 4));
			}
			p.save();
			p.translate(bx + bar_w + 5 + tick_label_w + 6 + fm.ascent(), bt + bh / 2);
			p.rotate(-90);
			int tw = fm.horizontalAdvance(m_surf_z_label);
			p.drawText(-tw / 2, 0, m_surf_z_label);
			p.restore();
		}
	}
}


void PlotWidget::renderTitle(QPainter &p, int left, int pw, int top)
{
	// In faceted mode the per-panel title replaces the global title; the
	// outer grid driver draws the global title once above the grid.
	QString title = m_facet_render_active ? m_facet_panel_title : m_title;
	if (title.isEmpty()) return;

	QFont titleFont = plot_font(m_facet_render_active ? TEXT_SIZE : TITLE_SIZE);
	titleFont.setBold(true);
	p.setFont(titleFont);
	p.setPen(QPen(pal().axis, 1));
	QFontMetrics tfm(titleFont);
	if (m_facet_render_active) title = tfm.elidedText(title, Qt::ElideRight, pw);
	// Centred over the frame, but always within the plot, as the title of a faceted plot.
	const int x_min = m_facet_render_active ? left : left - MARGIN_LEFT + 4 + letterWidth();
	const int x_max = m_facet_render_active ? left + pw : left + pw + m_color_bar_space + MARGIN_RIGHT - 4;
	title = tfm.elidedText(title, Qt::ElideRight, x_max - x_min);
	int tw = tfm.horizontalAdvance(title);
	p.drawText(std::max(x_min, std::min(left + (pw - tw) / 2, x_max - tw)), top - 4, title);

	// Restore base font
	QFont font = plot_font(TEXT_SIZE);
	p.setFont(font);
}


// ── Cache ───────────────────────────────────────────────────────────

void PlotWidget::rebuildCache()
{
	int w = width();
	int h = height();

	m_cache = QPixmap(QSize(w, h) * devicePixelRatioF());
	m_cache.setDevicePixelRatio(devicePixelRatioF());

	// Hit targets are populated only during on-screen rendering (here),
	// never during exports — savePNG/PDF/SVG render at different scales and
	// would corrupt the screen-space cache.
	m_hit_targets.clear();
	m_track_hits.clear();
	m_hover_track = -1;
	m_collect_hits = true;

	const PlotPalette colors = plotPalette(Theme::isDark(), m_colors, colorNames());
	PaletteScope palette(colors, m_font_family);
	QPainter painter(&m_cache);
	if (m_mode == Mode::Empty) {
		m_cache.fill(pal().background);
		if (!m_message.isEmpty())
		{
			painter.setPen(pal().muted);
			painter.drawText(QRect(0, 0, w, h), Qt::AlignCenter | Qt::TextWordWrap, m_message);
		}
	} else {
		renderPlot(painter, w, h);
	}

	m_collect_hits = false;
	m_cache_valid = true;
}

void PlotWidget::paintEvent(QPaintEvent *)
{
	if (!m_cache_valid)
		rebuildCache();

	QPainter p(this);
	if (!m_cache.isNull())
		p.drawPixmap(0, 0, m_cache);

	// The track under the cursor, drawn over the cached plot: full colour on a
	// halo, with its data points, so it stands out from the others.
	if (m_hover_track >= 0 && m_hover_track < (int) m_track_hits.size())
	{
		PaletteScope palette(plotPalette(Theme::isDark()));
		const TrackHit &t = m_track_hits[(size_t) m_hover_track];
		p.setRenderHint(QPainter::Antialiasing);
		p.scale(m_scale, m_scale);
		QColor halo = pal().background;
		halo.setAlpha(230);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(halo, 5.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		for (auto &line : t.lines) p.drawPolyline(line);
		p.setPen(QPen(t.color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		for (auto &line : t.lines) p.drawPolyline(line);
		p.setPen(QPen(halo, 1.0));
		p.setBrush(t.color);
		for (auto &pt : t.points)
			p.drawEllipse(pt, 3.0, 3.0);
	}
}

void PlotWidget::resizeEvent(QResizeEvent *)
{
	m_cache_valid = false;
}


// ── Click-to-source hit testing ─────────────────────────────────────
//
// The hit cache is rebuilt from scratch on every paintEvent that triggers a
// rebuildCache; mouse handlers gate on m_cache_valid so a hover that arrives
// after a resize and before the next paint doesn't consult stale positions.

static bool find_nearest_hit(const std::vector<PlotWidget::HitTarget> &targets,
                             const QPointF &cursor, double tolerance,
                             intptr_t &out_row)
{
	double best_d2 = tolerance * tolerance;
	bool found = false;
	for (auto &t : targets) {
		double dx = t.pos.x() - cursor.x();
		double dy = t.pos.y() - cursor.y();
		double d2 = dx * dx + dy * dy;
		if (d2 <= best_d2) {
			best_d2 = d2;
			out_row = t.source_row;
			found = true;
		}
	}
	return found;
}

// Distance from a point to the segment [a, b].
static double segment_distance(const QPointF &p, const QPointF &a, const QPointF &b)
{
	QPointF ab = b - a, ap = p - a;
	double len2 = ab.x() * ab.x() + ab.y() * ab.y();
	double t = (len2 > 0) ? std::clamp((ap.x() * ab.x() + ap.y() * ab.y()) / len2, 0.0, 1.0) : 0.0;
	QPointF q = a + t * ab - p;
	return std::sqrt(q.x() * q.x() + q.y() * q.y());
}

int PlotWidget::findTrack(const QPointF &pos) const
{
	// The track whose drawn line passes closest to the cursor, within the tolerance. Drawn later means on top, so
	// on a tie the later track wins, as it is the one the user sees.
	int best = -1;
	double best_d = HIT_TOLERANCE_PX;
	for (int i = 0; i < (int) m_track_hits.size(); i++)
	{
		const TrackHit &t = m_track_hits[(size_t) i];
		if (!t.bounds.adjusted(-best_d, -best_d, best_d, best_d).contains(pos)) continue;
		for (auto &line : t.lines)
		{
			// A single point is a segment of length 0.
			for (int k = 0; k < std::max(1, int(line.size()) - 1); k++)
			{
				double d = segment_distance(pos, line[k], line[std::min(k + 1, int(line.size()) - 1)]);
				if (d <= best_d) { best_d = d; best = i; }
			}
		}
	}
	return best;
}

void PlotWidget::setHoverTrack(int index, const QPoint &global_pos)
{
	if (index == m_hover_track) return;
	m_hover_track = index;
	update();
	if (index < 0) {
		QToolTip::hideText();
		return;
	}
	const QString &label = m_track_hits[(size_t) index].label;
	if (m_track_hits[(size_t) index].rows.empty()) {
		QToolTip::showText(global_pos, label, this);
		return;
	}
	QString hint = tr("Click to open in the data");
	QToolTip::showText(global_pos, label.isEmpty() ? hint : label + QStringLiteral("\n") + hint, this);
}

void PlotWidget::mousePressEvent(QMouseEvent *event)
{
	// 3D scatter: a press starts a rotation, or a click if the mouse does not move (see mouseReleaseEvent).
	if (m_mode == Mode::Scatter3D && event->button() == Qt::LeftButton)
	{
		m_s3_pressed = true;
		m_s3_dragging = false;
		m_s3_press_pos = event->position();
		event->accept();
		return;
	}
	if (event->button() != Qt::LeftButton || !m_cache_valid
	    || (m_hit_targets.empty() && m_track_hits.empty())) {
		QWidget::mousePressEvent(event);
		return;
	}

	intptr_t row = INVALID_ROW;
	if (find_nearest_hit(m_hit_targets, event->position() / m_scale, HIT_TOLERANCE_PX, row)) {
		event->accept();
		emit pointClicked(row);
		return;
	}
	// A track: open the row of its data point nearest to the cursor.
	int track = findTrack(event->position() / m_scale);
	if (track >= 0)
	{
		const TrackHit &t = m_track_hits[(size_t) track];
		double best = 1e300;
		for (size_t k = 0; k < t.points.size(); k++)
		{
			QPointF q = t.points[k] - event->position() / m_scale;
			double d2 = q.x() * q.x() + q.y() * q.y();
			if (k < t.rows.size() && d2 < best && t.rows[k] != INVALID_ROW) { best = d2; row = t.rows[k]; }
		}
		if (row != INVALID_ROW) {
			event->accept();
			emit pointClicked(row);
			return;
		}
	}
	QWidget::mousePressEvent(event);
}

void PlotWidget::mouseMoveEvent(QMouseEvent *event)
{
	if (m_mode == Mode::Scatter3D && m_s3_pressed && (event->buttons() & Qt::LeftButton))
	{
		QPointF d = event->position() - m_s3_press_pos;
		if (!m_s3_dragging && std::hypot(d.x(), d.y()) < 3.0) return;
		m_s3_dragging = true;
		m_s3_yaw += d.x() * 0.010;
		m_s3_pitch = std::clamp(m_s3_pitch + d.y() * 0.010, -1.5, 1.5);
		m_s3_press_pos = event->position();
		setCursor(Qt::ClosedHandCursor);
		m_cache_valid = false;
		update();
		event->accept();
		return;
	}
	bool over = false;
	if (m_cache_valid && !m_hit_targets.empty()) {
		intptr_t row = INVALID_ROW;
		over = find_nearest_hit(m_hit_targets, event->position() / m_scale,
		                        HIT_TOLERANCE_PX, row);
	}
	if (m_cache_valid && !m_track_hits.empty())
	{
		int track = over ? -1 : findTrack(event->position() / m_scale);
		setHoverTrack(track, event->globalPosition().toPoint());
		over = over || (track >= 0 && !m_track_hits[(size_t) track].rows.empty());
	}
	if (over != m_hover_on_target) {
		m_hover_on_target = over;
		if (over) setCursor(Qt::PointingHandCursor);
		else      unsetCursor();
	}
	QWidget::mouseMoveEvent(event);
}

void PlotWidget::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_mode == Mode::Scatter3D && m_s3_pressed && event->button() == Qt::LeftButton)
	{
		bool dragged = m_s3_dragging;
		m_s3_pressed = false;
		m_s3_dragging = false;
		unsetCursor();
		m_hover_on_target = false;
		intptr_t row = INVALID_ROW;
		if (!dragged && m_cache_valid
		    && find_nearest_hit(m_hit_targets, event->position() / m_scale, HIT_TOLERANCE_PX, row))
			emit pointClicked(row);
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void PlotWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (m_mode == Mode::Scatter3D && event->button() == Qt::LeftButton)
	{
		resetView3D();
		event->accept();
		return;
	}
	QWidget::mouseDoubleClickEvent(event);
}

void PlotWidget::leaveEvent(QEvent *event)
{
	setHoverTrack(-1, QPoint());
	if (m_hover_on_target) {
		m_hover_on_target = false;
		unsetCursor();
	}
	QWidget::leaveEvent(event);
}


// ── Colors ───────────────────────────────────────────────────────────

void PlotWidget::setColors(const PlotColors &colors)
{
	if (colors == m_colors) return;
	m_colors = colors;
	m_cache_valid = false;
	update();
}

const std::vector<QString> *PlotWidget::facetLegendLabels() const
{
	switch (m_facet_inner_mode)
	{
	case FacetInnerMode::Histogram:      return &m_facet_hist_group_labels;
	case FacetInnerMode::BoxPlot:        return &m_facet_box_secondary_labels;
	case FacetInnerMode::BarChart:       return &m_facet_bar_group_labels;
	case FacetInnerMode::GroupedScatter: return &m_facet_color_labels;
	case FacetInnerMode::EffectsPlot:    return &m_facet_eff_curve_labels;
	case FacetInnerMode::Scatter:
	case FacetInnerMode::Ridges:         // the names are on the axis
	case FacetInnerMode::Heatmap:        break;
	}
	return nullptr;
}

std::vector<QString> PlotWidget::colorNames() const
{
	if (hasContinuousColors()) return {};
	std::vector<QString> names;
	switch (m_mode)
	{
	case Mode::Empty:
	case Mode::Surface:
		return {};   // nothing, or a colour map
	case Mode::GroupedScatter:
		names = m_color_labels;
		if (m_style_labels.empty())
		{
			names.clear();
			for (auto &gd : m_group_data) names.push_back(gd.label);
		}
		break;
	case Mode::BoxPlot:
		names = m_box_secondary_labels;
		break;
	case Mode::Histogram:
		names = m_hist_group_labels;
		break;
	case Mode::Ridges:
		names = m_ridge_rows;
		break;
	case Mode::BarChart:
		names = m_bar_group_labels;
		break;
	case Mode::LinePlot:
		// Over a background of other curves, the main one is not a group.
		for (auto &curve : m_line_curves)
		{
			if (!curve.highlight) return { QString() };
			names.push_back(curve.name);
		}
		break;
	case Mode::EffectsPlot:
		// The curves of the styles of a group share its colour.
		if (!m_eff_style_labels.empty()) names = m_eff_color_labels;
		else for (auto &curve : m_eff_curves) names.push_back(curve.label);
		break;
	case Mode::Scatter3D:
		for (auto &group : m_s3_groups)
		{
			if (group.color_index >= (int) names.size()) names.resize(size_t(group.color_index) + 1);
			names[(size_t) group.color_index] = group.label;
		}
		break;
	case Mode::Facet:
		if (auto *labels = facetLegendLabels()) names = *labels;
		else if (m_facet_inner_mode == FacetInnerMode::Ridges) names = m_facet_ridge_levels;
		break;
	case Mode::Scatter:
	case Mode::Heatmap:
	case Mode::PpcDiscrete:
		break;
	}
	if (names.empty()) names.push_back(QString());
	return names;
}

QColor PlotWidget::colorOf(int index, bool dark) const
{
	const auto palette = plotPalette(dark, m_colors, colorNames());
	return palette.groups[size_t(std::max(colorSlot(index), 0)) % palette.groups.size()];
}

const std::vector<QString> &PlotWidget::ridgeLevels() const
{
	return m_mode == Mode::Facet ? m_facet_ridge_levels : m_ridge_rows;
}

int PlotWidget::colorSlot(int index) const
{
	const auto &levels = ridgeLevels();
	const PlotColors shared{ m_colors.palette, m_colors.sequence, {} };
	const size_t count = plotPalette(false, shared, {}).groups.size();
	if (levels.size() <= count) return index;
	auto chosen = [&](size_t i) { return i < levels.size() && m_colors.custom.contains(levels[i]); };
	if (chosen(size_t(std::max(index, 0)))) return index;
	// The first color of the palette, from a row that has it.
	for (size_t i = 0; i < levels.size(); i += count)
		if (!chosen(i)) return int(i);
	return 0;
}


// ── Export ───────────────────────────────────────────────────────────

Figure PlotWidget::figure(QSizeF size, bool clip)
{
	Figure figure;
	if (!hasData()) return figure;
	figure.size = size.isEmpty() ? QSizeF(this->size()) : size;
	figure.title = m_title;
	figure.background = plotPalette(false).background;
	figure.paint = [this, clip, size = figure.size](QPainter &painter) {
		// Figures have a white background whatever the interface theme.
		const PlotPalette colors = plotPalette(false, m_colors, colorNames());
		PaletteScope palette(colors, m_font_family);
		const int w = int(std::lround(size.width())), h = int(std::lround(size.height()));
		if (clip) s_place = QRect(0, 0, int(std::ceil(w / m_scale)), int(std::ceil(h / m_scale)));
		renderPlot(painter, w, h);
		s_place = QRect();
	};
	return figure;
}

} // namespace phonometrica
