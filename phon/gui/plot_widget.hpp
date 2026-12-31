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
 * Purpose: Reusable plot widget supporting scatter plots, grouped scatter plots with confidence ellipses,             *
 *          box plots, histograms and bar charts. Follows the same rendering pattern as SpectrumView.                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PLOT_WIDGET_HPP
#define PHONOMETRICA_PLOT_WIDGET_HPP

#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>
#include <QWidget>
#include <QPixmap>
#include <QPolygonF>
#include <functional>
#include <phon/gui/eda_density2d.hpp>
#include <phon/gui/eda_loess.hpp>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/plot_axis.hpp>
#include <phon/gui/plot_references.hpp>
#include <phon/gui/theme/plot_palette.hpp>

namespace phonometrica {

class PlotWidget : public QWidget
{
	Q_OBJECT

public:

	/// Sentinel for a point that has no single source-row provenance (e.g.
	/// pooled aggregates in grouped scatter, or any caller that did not
	/// supply source_rows). pointClicked is never emitted for these.
	static constexpr intptr_t INVALID_ROW = -1;

	/// Pixel tolerance for click-to-point hit testing. Set generously so the
	/// affordance feels forgiving on dense plots; the nearest target wins
	/// among all targets within this radius.
	static constexpr double HIT_TOLERANCE_PX = 6.0;

	enum class RefLine
	{
		None,
		HorizontalAtZero,
		HorizontalAtHalf,  // dashed line at y = 0.5 (for scaled residuals)
		Diagonal
	};

	/// One clickable point in screen-pixel coordinates. Populated during
	/// rebuildCache when m_collect_hits is true; cleared on every rebuild.
	struct HitTarget
	{
		QPointF pos;       // pixel center on the cached pixmap
		intptr_t source_row = INVALID_ROW;
	};


	explicit PlotWidget(QWidget *parent = nullptr);

	/// Scatter plot. reverse_x / reverse_y invert the corresponding axis
	/// (useful for formant charts where higher values go left/down).
	/// source_rows, when non-empty, must align 1:1 with x/y. Each entry is
	/// a 0-based source-table row index used by pointClicked. Pass an
	/// empty vector to disable click-to-source for this plot.
	void setData(std::vector<double> x, std::vector<double> y,
	             const QString &x_label, const QString &y_label,
	             const QString &title, RefLine ref = RefLine::None,
	             bool reverse_x = false, bool reverse_y = false,
	             std::vector<QString> point_labels = {},
	             std::vector<intptr_t> source_rows = {});

	/// Grouped scatter plot. Each point belongs to a named group (groups[i]).
	/// Optionally shows per-group mean markers and confidence ellipses.
	/// chi2_scale is the chi-squared(2) quantile for the desired confidence level
	/// (e.g. 2.2946 for 68.27%, 5.991 for 95%). For 2 df: -2*ln(1-p).
	/// point_labels, when non-empty, renders text at each point position
	/// instead of filled circles. point_labels[i] is the text for point i.
	///
	/// style_groups, when non-empty, introduces a second grouping dimension:
	/// color encodes the base group (groups[i]), while line/marker style
	/// encodes the style group (style_groups[i]). Ellipses are computed for
	/// each (group, style_group) combination; same-vowel ellipses share a
	/// color but differ in dash pattern and marker shape.
	///
	/// source_rows, when non-empty, must align 1:1 with x/y/groups (etc.) and
	/// carries the source-table row index for each input point. Pass an empty
	/// vector to disable click-to-source (e.g. for pooled cell aggregates).
	void setGroupedScatterData(std::vector<QString> groups,
	                           std::vector<double> x, std::vector<double> y,
	                           const QString &x_label, const QString &y_label,
	                           const QString &title,
	                           bool show_means, bool show_ellipses,
	                           double chi2_scale = 2.2946,
	                           bool reverse_x = false, bool reverse_y = false,
	                           std::vector<QString> point_labels = {},
	                           std::vector<QString> style_groups = {},
	                           std::vector<intptr_t> source_rows = {},
	                           bool show_regression_lines = false,
	                           const std::vector<QString> &group_levels = {},
	                           const std::vector<QString> &style_levels = {});

	struct GroupData;

	/// Paths of a formant chart: a grouped scatter plot whose groups have a path (and tracks, see GroupData) instead of
	/// points. The groups are numbered by color_labels and style_labels, which are those of the legend; without groups,
	/// there is a single one without a label. Only the ellipses of the groups are drawn, if show_ellipses is set.
	void setPathData(std::vector<GroupData> groups, std::vector<QString> color_labels, std::vector<QString> style_labels,
	                 const QString &x_label, const QString &y_label, const QString &title, const QString &caption,
	                 bool show_ellipses, bool reverse_x, bool reverse_y);

	/// In scatter plots, box plots and histograms with groups, group_levels and style_levels, when given, are
	/// the levels of groups and style_groups in the order in which they are shown; otherwise, they are shown in
	/// the order in which they are first seen.

	/// Box plot: groups[i] is the group label for values[i].
	/// source_rows, when non-empty, aligns 1:1 with values; only outliers
	/// become click targets (the box body is not a single observation).
	///
	/// style_groups, when non-empty, introduces a secondary categorical
	/// grouping: each X-axis cluster (groups[i]) holds one side-by-side
	/// dodged box per unique value of style_groups[i], colored by the
	/// secondary level. Used by EDA when both an X categorical and a
	/// within-X group factor are selected (e.g. F1 ~ task | gender).
	///
	/// show_mean marks each box's mean with a red diamond.
	void setBoxPlotData(std::vector<QString> groups, std::vector<double> values,
	                    const QString &x_label, const QString &y_label,
	                    const QString &title,
	                    std::vector<intptr_t> source_rows = {},
	                    std::vector<QString> style_groups = {},
	                    bool show_mean = false,
	                    const std::vector<QString> &group_levels = {},
	                    const std::vector<QString> &style_levels = {});

	/// 3D scatter plot, e.g. an F1 × F2 × F3 formant chart: X across, Y up,
	/// Z in depth, in an orthographic projection that the user rotates by
	/// dragging (double-click: back to the initial view). Each group has its
	/// colour; symbols, when given, are drawn as text instead of dots. With
	/// show_means, each group's mean is marked and labelled with the group's
	/// name. reverse_* invert an axis (formant charts: high values left and
	/// down). Points with source rows are click targets (a click without
	/// dragging). With show_ellipsoids, each group with at least 4 points
	/// gets its confidence ellipsoid (mean ± ellipsoid_scale standard
	/// deviations along the principal axes of its covariance; ellipsoid_scale
	/// is the square root of the chi-squared quantile with 3 degrees of
	/// freedom at the confidence level), drawn as its outline on screen with
	/// its three principal rings.
	struct Scatter3DGroup {
		QString label;
		std::vector<double> x;
		std::vector<double> y;
		std::vector<double> z;
		std::vector<QString> symbols;
		std::vector<intptr_t> source_rows;
		int color_index = 0;
	};
	void setScatter3DData(std::vector<Scatter3DGroup> groups,
	                      const QString &x_label, const QString &y_label, const QString &z_label,
	                      const QString &title,
	                      bool reverse_x, bool reverse_y, bool reverse_z,
	                      bool show_means, bool show_legend,
	                      bool show_ellipsoids = false, double ellipsoid_scale = 0);
	/// Back to the initial view of a 3D scatter plot.
	void resetView3D();
	// Set the view of the 3D scatter: yaw (turn about the vertical axis) and pitch (tilt), in radians.
	void setView3D(double yaw, double pitch);
	double yaw3D() const { return m_s3_yaw; }
	double pitch3D() const { return m_s3_pitch; }
	static constexpr double defaultYaw3D() { return S3_YAW; }
	static constexpr double defaultPitch3D() { return S3_PITCH; }

	/// Whether histograms draw their bars (default) or only their density
	/// curves (see setDensityCurves), kept until changed. Without bars, the
	/// axes cover the curves, which are drawn filled; the curves are then
	/// expected to be densities rather than scaled to the counts.
	void setHistogramBars(bool show);

	/// LOESS smoother over scatter plots, kept until changed: one curve for
	/// the points, or one per group, in the group's colour, over the range of
	/// its x values, with its 95% confidence band (see eda_loess.hpp). span is
	/// the fraction of the points in each local fit. The fits are computed
	/// when first drawn and kept with the data.
	void setLoess(bool on, double span);

	/// Whether scatter plots draw their points (default), kept until changed. Without them, only what is computed from the
	/// points is drawn, over the same axes: means, ellipses, contours and lines. There is nothing to click.
	void setPointsVisible(bool visible);

	/// Density contours of a scatter plot, to call after its data: those of the points, or of each group. A region is
	/// filled behind the points, and its outline is drawn over them. The axes cover the regions.
	void setPointContours(std::vector<eda::DensityRegion> regions);
	void setGroupContours(const std::function<std::vector<eda::DensityRegion>(const GroupData &)> &regions);

	/// Overlays of box plots, kept until changed: every value as a point,
	/// jittered sideways (each point with a source row is a click target;
	/// outliers are then not drawn twice), and a violin (kernel density of
	/// the values, trimmed to their range, every violin of the same area)
	/// behind a narrower box.
	void setBoxOverlays(bool points, bool violins);

	/// Histogram: a single array of numeric values. nbins=0 means auto (Sturges' rule).
	void setHistogramData(std::vector<double> values,
	                      const QString &x_label, const QString &y_label,
	                      const QString &title, int nbins = 0);

	/// Grouped (overlaid) histogram. groups[i] is the group label for values[i].
	/// Bin edges are computed from the pooled value range so the overlaid
	/// histograms are directly comparable. nbins=0 means auto (Sturges' rule
	/// on the pooled sample size). Each group renders as a translucent fill
	/// with a distinct outline color.
	void setHistogramData(std::vector<double> values, std::vector<QString> groups,
	                      const QString &x_label, const QString &y_label,
	                      const QString &title, int nbins = 0,
	                      const std::vector<QString> &group_levels = {});

	/// Bar chart: category labels and their counts.
	void setBarChartData(std::vector<QString> labels, std::vector<int> counts,
	                     const QString &x_label, const QString &y_label,
	                     const QString &title);

	/// Grouped (dodged) bar chart. counts_by_group[g][c] is the count for the
	/// g-th group in the c-th category. group_labels[g] is the legend label
	/// for the g-th group; group_labels.size() == counts_by_group.size().
	/// Within each category, one side-by-side sub-bar is drawn per group.
	void setBarChartData(std::vector<QString> labels,
	                     std::vector<QString> group_labels,
	                     std::vector<std::vector<int>> counts_by_group,
	                     const QString &x_label, const QString &y_label,
	                     const QString &title);

	/// How the bars of the groups of a category are laid out (grouped bar
	/// charts only): side by side, stacked, or stacked and rescaled so that
	/// each category totals 100 (the shares of the groups within each
	/// category). Kept until changed. Bars with error bars are always side by
	/// side.
	enum class BarLayout { Dodge, Stack, Fill };
	void setBarLayout(BarLayout layout);

	/// Bar chart of arbitrary values, e.g. means with error bars, or counts in
	/// a stacked layout. values[g][c] is the bar of group g in category c
	/// (group_labels empty: a single series, values has one row); NaN leaves
	/// the bar out. Values may be negative: bars start at 0. err_lo / err_hi,
	/// empty or of the same shape as values, are the bounds of the error bars
	/// (NaN: none). caption is a one-line note under the title (e.g. what the
	/// error bars show). Under the Fill layout, values are rescaled to
	/// percentages of their category and labelled when there is room.
	void setBarValueData(std::vector<QString> labels,
	                     std::vector<QString> group_labels,
	                     std::vector<std::vector<double>> values,
	                     std::vector<std::vector<double>> err_lo,
	                     std::vector<std::vector<double>> err_hi,
	                     const QString &x_label, const QString &y_label,
	                     const QString &title, const QString &caption = QString());

	/// Horizontal dashed lines over a bar chart, at the given values (e.g. the
	/// limits of the variance inflation factors). The axis always reaches the
	/// first one. Cleared by the next data.
	void setBarReferenceLines(std::vector<double> values);

	/// A scale that gives a color to each value of a numeric variable. Its color bar is at the right of the plot.
	struct ColorScale
	{
		enum class Kind { Number, Count, Percent };   // how its values are written
		double lo = 0;            // the values beyond the limits have the color of the nearest one
		double hi = 1;
		QString label;            // the title of the bar
		Kind kind = Kind::Number;
		bool from_zero = false;   // shades of the main color that start from the background, for amounts (counts,
		                          // percentages); otherwise viridis, or shades of gray with a gray palette
	};

	/// The color scale of a heatmap, of the points of a scatter plot (see setPointValues) or of the tracks of an effects
	/// plot (see EffectsTrace), and of their panels in a faceted plot. Kept until changed.
	void setColorScale(std::optional<ColorScale> scale);
	const std::optional<ColorScale> &colorScale() const { return m_color_scale; }

	/// Whether the colors of the plot are those of a continuous scale, so that there is no main color to choose.
	bool hasContinuousColors() const { return m_color_scale && !m_color_scale->from_zero; }

	/// Call after setData: the values of the points on the color scale, aligned with them.
	void setPointValues(std::vector<double> values);

	/// Heatmap of a table of two categorical variables.
	/// x_labels are the column labels (ordered left-to-right); y_labels are
	/// the row labels (ordered top-to-bottom). values[r][c] is the value of
	/// the (y_labels[r], x_labels[c]) cell, which has the color of this value
	/// (see setColorScale) and shows it as text. A cell whose value is NaN is
	/// left blank.
	void setHeatmapData(std::vector<QString> x_labels,
	                    std::vector<QString> y_labels,
	                    std::vector<std::vector<double>> values,
	                    const QString &x_label, const QString &y_label,
	                    const QString &title);

	/// Line plot: multiple named curves on the same axes.
	/// Used for posterior density plots and other multi-curve displays.
	///
	/// When `highlight` is false the curve is drawn first as a thin, muted
	/// background line shared across all background curves (useful for
	/// posterior-predictive overlays where many replicate curves should sit
	/// behind a single bold observed curve).  Highlight curves draw on top
	/// at full weight in distinct palette colours and appear in the legend.
	/// Highlight curves can opt out of the translucent fill (`fill`), be
	/// dashed, take a fixed colour (otherwise the palette's), and be left out
	/// of the legend by leaving `name` empty.
	struct LineCurve {
		QString name;
		std::vector<double> x;
		std::vector<double> y;
		bool highlight = true;
		bool fill = true;
		bool dashed = false;
		QColor color;
	};
	void setLinePlotData(std::vector<LineCurve> curves,
	                     const QString &x_label, const QString &y_label,
	                     const QString &title);
	const std::vector<LineCurve> &lineCurves() const { return m_line_curves; }

	/// Posterior-predictive bar / rootogram point.  Each entry contributes a
	/// solid bar at (x, obs), a vertical I-bar from (x, exp_lo) to (x, exp_hi),
	/// and a marker at (x, exp_mean).  Markers across consecutive points are
	/// connected by a thin line for the rootogram variant.
	struct PpcBarPoint {
		double x = 0;
		double obs = 0;
		double exp_mean = 0;
		double exp_lo = 0;
		double exp_hi = 0;
	};
	/// Discrete posterior-predictive plot.  When `integer_x_ticks` is true,
	/// the x-axis ticks are thinned out when there are many bars (rootogram
	/// style).  When false, every bar has its tick (binomial bars over {0, 1}).
	/// The points must be equally spaced.
	void setPpcDiscreteData(std::vector<PpcBarPoint> points,
	                        const QString &x_label, const QString &y_label,
	                        const QString &title,
	                        bool integer_x_ticks);

	/// Effects plot: one or more fitted curves (or sets of points), each with
	/// its own confidence-interval ribbon (or vertical error bars). Used to
	/// visualise the model-implied effect of a focal predictor while other
	/// predictors are held fixed; with two or more curves, an additional by-
	/// factor (the curve label) shows how the focal effect varies across
	/// levels of a second predictor.
	///
	/// Each EffectsCurve holds its own x / fit / ci_lower / ci_upper vectors
	/// (all the same length within a curve). Across curves the lengths can
	/// differ, but in practice all curves share a common grid layout.
	///
	/// Numeric focal: x is the focal variable's continuous value, the same
	/// across all curves. Each curve renders as a coloured line with a
	/// translucent CI ribbon. level_labels must be empty.
	///
	/// Categorical focal: x carries integer focal positions (with optional
	/// per-curve dodge offset, e.g. 0.0 ± 0.15 to separate by-curves
	/// horizontally). level_labels has the focal-level text labels (one per
	/// focal level, drawn at integer positions on the x-axis). Each curve
	/// renders as connected markers with vertical error-bar caps.
	///
	/// caption is an optional one-line annotation drawn under the title;
	/// pass an empty string for no caption.
	///
	/// curve.label is shown in a top-right legend; if all curves have empty
	/// labels, no legend is drawn (single-curve case).
	///
	/// color_index and style_index give the curve the colour of a group and the
	/// line type (and marker) of a style; by default the colour is that of its
	/// position in the list, and the line is solid. See setEffectsStyles for
	/// the legend of a plot whose curves have both.
	///
	/// traces are individual tracks drawn behind the
	/// curve as thin translucent lines in the curve's colour, e.g. the f0 or
	/// formant track of each token in the Trajectory plot of the Explore tab,
	/// or with a categorical focal, the means of each speaker. A NaN is a gap.
	/// fit may then be empty or all NaN to show the tracks alone. When a
	/// trace has source rows (aligned with x/y), the whole track is a click
	/// target: hovering it highlights it and shows its label as a tooltip,
	/// and clicking it emits pointClicked with the row of the nearest point.
	/// A trace with a label but no source rows (one that stands for several
	/// rows) is highlighted and shows its label, but cannot be clicked.
	/// With a color scale (see setColorScale), a trace that has a value has
	/// its color, and the curves are in the neutral color of the axes.
	struct EffectsTrace {
		std::vector<double> x;
		std::vector<double> y;
		std::vector<intptr_t> source_rows;
		QString label;
		double value = std::numeric_limits<double>::quiet_NaN();
	};
	/// Points drawn with a curve: the observations behind a prediction, or
	/// statistics with their intervals. Those with a source row are click
	/// targets; those without one show their label, if any, when they are
	/// hovered. Without a curve (empty x and fit), the points stand alone.
	struct EffectsPoints {
		enum class Kind {
			Data,        // small and transparent, behind the curve
			Units,       // means of speakers, for example: larger, behind the curve too
			Statistics   // with intervals, over the curve
		};
		Kind kind = Kind::Data;
		bool hollow = false;   // statistics: hollow markers, to tell them from the predictions of a categorical focal
		std::vector<double> x;
		std::vector<double> y;
		std::vector<double> lower;           // statistics: their intervals (NaN: none), or empty
		std::vector<double> upper;
		std::vector<intptr_t> source_rows;   // aligned with x, or empty
		std::vector<QString> labels;         // aligned with x, or empty
	};
	struct EffectsCurve {
		QString label;
		std::vector<double> x;
		std::vector<double> fit;
		std::vector<double> ci_lower;
		std::vector<double> ci_upper;
		std::vector<EffectsTrace> traces;
		EffectsPoints points;
		int color_index = -1;   // -1: the position of the curve
		int style_index = -1;   // -1: no style (solid line)
	};
	void setEffectsPlotData(std::vector<EffectsCurve> curves,
	                        const QString &x_label, const QString &y_label,
	                        const QString &title,
	                        const QString &caption = QString(),
	                        std::vector<QString> level_labels = {},
	                        bool show_ci = true,
	                        bool show_legend = true);

	/// Call AFTER setEffectsPlotData when the curves have styles: the names
	/// of the colours and of the styles, for a legend in two sections as in
	/// grouped scatter plots. Without styles, the legend lists the curves.
	/// (Faceted plots: FacetedPlot::style_labels.)
	void setEffectsStyles(std::vector<QString> color_labels, std::vector<QString> style_labels);

	/// The number of line types; the styles beyond it use the same ones again.
	static int styleCount();

	/// Draw the lines of an effects plot with a numeric focal (curves, their
	/// ribbons and their traces) as smooth curves rather than straight
	/// segments. The interpolation is shape-preserving (monotone piecewise
	/// cubic Hermite, as R's splinefun(method = "monoH.FC")): it goes through
	/// every point and never overshoots, so peaks and valleys stay at the
	/// data points. Off by default; kept until changed.
	void setSmoothCurves(bool smooth);

	/// Surface plot: a prediction over a grid of two numeric predictors, drawn
	/// as a filled colour map (viridis) with contour lines and a colour bar.
	/// Used for the effects of tensor product smooths te(x, z), and more
	/// generally for any pair of numeric predictors.
	///
	/// x (nx values) and y (ny values) are the grid coordinates, increasing.
	/// Each panel holds z[j * nx + i], the value at (x[i], y[j]); NaN cells
	/// are left blank. Several panels (one per level of a by-factor) are laid
	/// out in a grid and share the colour scale and contour levels, so they
	/// are directly comparable. data_x / data_y, if given (one vector per
	/// panel, or a single vector for all), are observed points drawn as small
	/// dots, showing where the surface is supported by data.
	struct SurfacePanel {
		QString label;
		std::vector<double> z;
		std::vector<double> data_x;
		std::vector<double> data_y;
	};
	void setSurfaceData(std::vector<double> x, std::vector<double> y,
	                    std::vector<SurfacePanel> panels,
	                    const QString &x_label, const QString &y_label,
	                    const QString &z_label, const QString &title,
	                    const QString &caption = QString(),
	                    bool show_colorbar = true);

	/// Lines over a scatter plot, cleared by the next setData() or clear(): the binned quantile lines of the plot
	/// of the scaled residuals against the predictions. A line with points (x, y in data coordinates) is drawn
	/// solid over the points, thicker when `emphasis` is set (the median); a line with an empty x and a single y
	/// is a horizontal reference across the plot, drawn thin and dashed (an expected quantile).
	struct GuideLine
	{
		std::vector<double> x;
		std::vector<double> y;
		bool emphasis = false;
	};
	void setGuideLines(std::vector<GuideLine> lines);

	/// Set (or clear) an OLS regression line to overlay on scatter plots.
	/// The line is y = intercept + slope * x, and r2 is displayed as an annotation.
	void setRegressionLine(double intercept, double slope, double r2);
	void clearRegressionLine();

	/// Set (or clear) a density curve to overlay on histograms.
	/// curve_x/curve_y define the polyline in data coordinates;
	/// the Y values are pre-scaled to the histogram count axis.
	void setDensityCurve(std::vector<double> curve_x, std::vector<double> curve_y);

	/// A KDE curve to overlay on a histogram. y values are pre-scaled to the
	/// histogram's count axis (so the curve visually matches the bars). When
	/// multiple curves are drawn (one per group in a grouped overlay), each
	/// uses GROUP_PALETTE[color_index]; color_index == -1 means the default
	/// "single-series" density color matched to the standard bar fill.
	struct DensityCurve
	{
		std::vector<double> x;
		std::vector<double> y;
		int color_index = -1;
	};
	/// Set multiple density curves (one per group for grouped histograms).
	/// Each curve has its own color_index into GROUP_PALETTE. The existing
	/// setDensityCurve overload is preserved and now stores a single curve
	/// internally with color_index == -1 (default density color).
	void setDensityCurves(std::vector<DensityCurve> curves);
	void clearDensityCurve();

	/// Ridgelines: the density curve of each level of a variable on a row of its own, whose name is on the Y axis. The first
	/// row is at the top, and a curve may cover a part of the row above it. All the curves have the same vertical scale. A
	/// row whose values do not make a curve shows them as ticks.
	struct Ridge
	{
		int row = 0;                  // from the top
		int color_index = 0;          // the level
		std::vector<double> x, y;     // the curve: y is its height, in rows
		std::vector<double> values;   // the ticks, if there is no curve
	};
	void setRidgeData(std::vector<Ridge> ridges, std::vector<QString> rows, const QString &x_label, const QString &y_label,
	                  const QString &title);

	/// Set fixed Y-axis tick positions (overrides auto-computed ticks).
	/// Used for scaled residual plots where ticks should be at 0, 0.25, 0.50, 0.75, 1.
	void setFixedYTicks(std::vector<double> ticks);
	void clearFixedYTicks();

	/// User-controlled X/Y range overrides. When set, the corresponding
	/// renderer uses these bounds instead of computing them from data.
	/// Apply to scatter, grouped scatter, boxplot, and histogram (Y for
	/// histograms is governed by max counts; we override the X axis only
	/// in that path). In faceted plots, the limits are those of each panel
	/// (see FacetCell::x_range).
	/// Calling clear*Range removes the override, restoring auto-fit.
	void setForcedXRange(double lo, double hi);
	void setForcedYRange(double lo, double hi);
	void clearForcedXRange();
	void clearForcedYRange();

	/// User override for the facet-grid layout: number of panels per row.
	/// 0 (the default) means auto: near-square with a built-in cap of 4
	/// columns so panels stay readable. Any positive value is used as-is
	/// (the user can request a single column or wider grids than the cap).
	void setFacetNColsOverride(int ncols);

	/// Cosmetic overrides used by the EDA Customize dialog: set the plot's
	/// title or axis labels directly, bypassing whatever setData/setHistogram
	/// Data/etc. set internally. Call AFTER the data setter so the values
	/// stick. Passing an empty string is a no-op (the default label from the
	/// data call remains).
	void setTitle(const QString &title);
	void setXLabel(const QString &label);
	void setYLabel(const QString &label);
	const QString &xLabel() const { return m_x_label; }
	const QString &title() const { return m_title; }
	const QString &yLabel() const { return m_y_label; }

	/// Box-plot summary statistics for one cluster (or one (cluster, secondary)
	/// pair in the dodged case). Populated by computeBoxStats.
	struct BoxStats
	{
		QString label;
		// Primary X-axis cluster label (e.g. "male"). Equals `label` when no
		// secondary grouping is active.
		QString primary_label;
		// Secondary within-cluster level (e.g. "formal"). Empty when no
		// secondary grouping is active.
		QString secondary_label;
		// Color index into GROUP_PALETTE for the secondary level. -1 when no
		// secondary grouping is active (box uses default BOX_FILL).
		int secondary_index = -1;

		double mean = 0;
		double median = 0;
		double q1 = 0;
		double q3 = 0;
		double whisker_lo = 0;
		double whisker_hi = 0;
		std::vector<double> outliers;
		// Per-outlier source row, aligned 1:1 with `outliers`. Populated
		// only when computeBoxStats was given source_rows; empty otherwise.
		std::vector<intptr_t> outlier_rows;
		// Every value of the box, sorted, with its source row (INVALID_ROW
		// when unknown): drawn as jittered points and as a violin when these
		// are on (see setBoxOverlays).
		std::vector<double> values;
		std::vector<intptr_t> rows;
	};

	/// Histogram bin descriptor. Populated by computeBins.
	struct HistBin
	{
		double lo = 0;
		double hi = 0;
		int count = 0;
		// Per-group counts when grouped histograms are active. group_counts[g]
		// is the count for the g-th group level (indexing into m_hist_group_labels).
		// Empty when the histogram is single-series; in that case `count` is the
		// total. Always equals the sum of group_counts when both are populated.
		std::vector<int> group_counts;
	};

	/// A thin line of a path plot, e.g. the formants of one token over time. The rows, if any, are a link to the data.
	struct PathTrace
	{
		std::vector<double> x, y;
		std::vector<intptr_t> source_rows;
		QString label;
	};

	/// Per-group data for grouped scatter plot. Populated by buildGroups.
	struct GroupData
	{
		QString label;
		std::vector<double> x;
		std::vector<double> y;
		std::vector<QString> symbols; // per-point text labels (empty vector = draw circles)
		double mean_x = 0;
		double mean_y = 0;
		// Confidence ellipse parameters (in data coordinates).
		// Semi-axes are pre-scaled by the chi-squared quantile.
		double ellipse_angle = 0; // rotation angle in radians
		double ellipse_a = 0;     // semi-axis along principal direction
		double ellipse_b = 0;     // semi-axis along minor direction
		bool ellipse_valid = false; // false when n < 3 or singular covariance

		// Per-group OLS regression of y on x. Always computed by
		// buildGroups when the group has ≥ 2 points and non-zero
		// x-variance; the m_show_group_regression flag governs whether
		// it gets drawn. reg_r2 is 0 when y is constant within the
		// group (no linear relationship to explain).
		bool   reg_valid = false;
		double reg_slope = 0;
		double reg_intercept = 0;
		double reg_r2 = 0;

		// Per-point source row, aligned 1:1 with x/y. Populated only when
		// buildGroups was given source_rows (not for pooled aggregates);
		// empty otherwise. INVALID_ROW for any index that runs past the
		// source_rows vector (defensive; should not occur in practice).
		std::vector<intptr_t> source_rows;

		// Two-factor grouping indices.
		// color_index selects into GROUP_PALETTE (base group, e.g. vowel).
		// style_index selects into STYLE_PENS (condition).
		// When no style dimension is active, both default to the sequential group index.
		int color_index = 0;
		int style_index = 0;

		// LOESS fit of y on x (see setLoess), computed when first drawn.
		eda::LoessCurve loess;
		bool loess_done = false;

		// Density contours of the group, if they are displayed (see setGroupContours).
		std::vector<eda::DensityRegion> contours;

		// Path of the group (see setPathData): its points in order, with an arrow at the last one, the name written near
		// the arrow, and the thin lines behind it.
		std::vector<double> path_x, path_y;
		QString path_name;
		std::vector<PathTrace> path_tracks;

		bool hasPath() const { return !path_x.empty() || !path_tracks.empty(); }
		// Extend a range so that it covers the path, the tracks and, if asked, the ellipse of the group.
		void extendRange(bool with_ellipse, double &xlo, double &xhi, double &ylo, double &yhi) const;
	};

	/// Inner plot type within a faceted grid. One of these is set by the
	/// caller via setFacetedData() and applied uniformly to every facet panel.
	enum class FacetInnerMode { Histogram, BoxPlot, Scatter, GroupedScatter, BarChart, Heatmap, EffectsPlot, Ridges };

	/// Per-panel data for a faceted layout. Only the fields relevant to the
	/// grid's inner mode are populated by the caller; the rest stay empty.
	/// The renderer iterates m_facet_cells, lays out a grid of sub-rectangles,
	/// and runs the matching inner renderer on each cell with the shared
	/// X/Y range so panels are visually comparable.
	struct FacetCell {
		QString label;  // e.g. "speaker_03" — shown as panel sub-title

		// The limits of the axes, on their scale. Without them, the axis covers the data of the panel.
		std::optional<std::pair<double, double>> x_range, y_range;

		// The categories of X in a box plot or an effects plot, or the rows of ridgelines, if they are not those of all the
		// panels.
		std::vector<QString> categories;

		// Histogram (single-series or grouped overlay; group_counts populated
		// only when the overall grid has m_facet_hist_group_labels set).
		std::vector<HistBin> bins;
		// Optional density-curve overlay(s) for histogram cells. One curve
		// per group when histogram is grouped; one curve total (with
		// color_index == -1) for ungrouped histograms. Empty = no density.
		std::vector<DensityCurve> density_curves;

		std::vector<Ridge> ridges;

		// BoxPlot (with optional dodged secondary grouping baked into
		// BoxStats.secondary_index / .secondary_label; the legend uses
		// m_facet_box_secondary_labels at the grid level).
		std::vector<BoxStats> boxes;

		// Scatter / GroupedScatter. For Scatter, x/y/point_labels/source_rows
		// are populated. For GroupedScatter, group_data + color/style_labels
		// at the grid level. show_regression and reg_* apply per-cell.
		std::vector<double> x;
		std::vector<double> y;
		std::vector<QString> point_labels;
		std::vector<intptr_t> source_rows;
		std::vector<double> point_values;   // on the color scale, or empty (see setPointValues)
		std::vector<GroupData> group_data;
		bool show_regression = false;
		double reg_intercept = 0;
		double reg_slope = 0;
		double reg_r2 = 0;
		// LOESS fit of the ungrouped scatter (see setLoess), computed when first drawn.
		eda::LoessCurve loess;
		bool loess_done = false;
		std::vector<eda::DensityRegion> contours;   // of the ungrouped scatter

		// BarChart (single-series or grouped). For grouped, bar_grouped_counts
		// is populated; the legend labels live at the grid level
		// (m_facet_bar_group_labels).
		std::vector<QString> bar_labels;
		std::vector<int> bar_counts;
		std::vector<std::vector<int>> bar_grouped_counts;
		// Bars of values (see setBarValueData): take precedence over the
		// counts when set. The group labels live at the grid level.
		std::vector<std::vector<double>> bar_values;
		std::vector<std::vector<double>> bar_err_lo;
		std::vector<std::vector<double>> bar_err_hi;

		// Heatmap. heatmap_values[r][c] is the value in row r (a Y level
		// at the grid level — see m_facet_heatmap_y_labels) and column c
		// (an X level — m_facet_heatmap_x_labels). All cells share the
		// same axes and the same color scale.
		std::vector<std::vector<double>> heatmap_values;

		// EffectsPlot (used by the Proportion plot type when faceted).
		// Each cell has its own set of curves; level labels (categorical
		// focal labels for the X axis) and curve labels (the by-Group
		// legend) live at the grid level for consistency across panels.
		std::vector<EffectsCurve> eff_curves;
	};

	/// A faceted plot: its panels, and what they have in common.
	struct FacetedPlot
	{
		FacetInnerMode mode = FacetInnerMode::Scatter;
		std::vector<FacetCell> cells;   // row by row

		// By default, the panels are laid out in a near-square grid (see setFacetNColsOverride), each with its label above
		// it and its tick labels. With `columns` > 0, they are a table with this number of columns: the labels of the
		// columns are above the first row and those of the rows on the right, and each of them is written once. The panels
		// of a column must then have the same X axis, and those of a row the same Y axis, since the tick labels are only on
		// the left and at the bottom.
		int columns = 0;
		std::vector<QString> column_labels, row_labels;   // may be empty
		std::vector<QString> row_names;                   // the name of the Y axis of each row, in place of `y_label`

		QString x_label, y_label, title;

		// The legend: the levels of the groups and of the styles. The cells must number their groups by these lists (pass
		// them to buildGroups and computeBoxStats), so that a group has the color and the shape of the legend in every
		// panel, whichever groups the panel has.
		std::vector<QString> group_labels, style_labels;

		// The X categories of all the panels, in order (box plot, effects plot with a categorical focal, heatmap), so that
		// they line up from one panel to the next, and the rows of a heatmap. The rows of ridgelines are the groups.
		std::vector<QString> categories;
		std::vector<QString> heatmap_rows;

		bool separate_y = false;        // the rows of panels show different variables
		bool reverse_axes = false;
		bool show_means = false;        // of the groups of a scatter plot, or of the boxes (red diamonds)
		bool show_ellipses = false;
		bool show_regression = false;   // of the groups of a scatter plot
	};

	void setFacetedData(FacetedPlot plot);

	/// The scales of the axes of the plot, whose data and limits are already on these scales. Kept until clear().
	void setAxisScales(AxisScale x, AxisScale y);

	void clear();
	// The curves of an effects plot (for tests).
	const std::vector<EffectsCurve> &effectsCurves() const { return m_eff_curves; }

	bool hasData() const;

	/// Clear the plot and show a short message in its place (for instance while its data are being computed). The
	/// next clear() or set*() removes it.
	void showMessage(const QString &text);
	QString message() const { return m_message; }

	/// The font family of the plot (empty: that of the application) and the size of its text (0: the default, 11), in
	/// pixels on the screen and in points in a figure. The margins, legends and markers follow the size. Kept until changed.
	void setTextStyle(const QString &family, double size);
	const QString &fontFamily() const { return m_font_family; }
	double textSize() const { return m_scale * 11; }

	/// The lines and notes drawn over the data, in every panel, with values on the scales of the axes. The axes make room
	/// for them, unless their limits are given (see setForcedXRange) or are those of a panel. Kept until changed.
	void setReferences(PlotReferences references);
	const PlotReferences &references() const { return m_references; }

	/// Whether the X and Y axes of the plot are numeric: those on which lines can be drawn. False for the Y axis if the rows
	/// of panels show different variables.
	std::pair<bool, bool> numericAxes() const;

	/// A letter such as "(a)" at the top left of the plot, for a figure that contains several plots. Kept until changed.
	void setLetter(const QString &letter) { m_letter = letter; m_cache_valid = false; update(); }

	/// The colours chosen by the user. They are kept when the data change.
	void setColors(const PlotColors &colors);
	const PlotColors &colors() const { return m_colors; }

	/// The names of the groups with a colour of their own, in the order of the legend: one empty name if the plot has no
	/// groups, none if its colours cannot be chosen (surfaces).
	std::vector<QString> colorNames() const;

	/// The colour of a group on the light or the dark background.
	QColor colorOf(int index, bool dark) const;

	/// The plot as a figure that can be saved (see figure_export.hpp), in the size of the widget or in the given size,
	/// with a white background whatever the interface theme. Empty if there is no plot. It must not outlive the widget. With
	/// `clip`, nothing is drawn beyond its size, for a page that contains several figures.
	Figure figure(QSizeF size = QSizeF(), bool clip = false);

	QSize sizeHint() const override { return {500, 400}; }

Q_SIGNALS:

	/// Emitted when the user left-clicks within HIT_TOLERANCE_PX of a plotted
	/// point that has a known source-table row (i.e. caller passed source_rows
	/// to the matching set*Data). source_row is 0-based. Never emitted for
	/// histogram bins, bar-chart bars, box bodies, density curves, regression
	/// lines, or pooled grouped-scatter cells.
	void pointClicked(intptr_t source_row);

protected:

	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

	// Click-to-source hit testing. mousePressEvent picks the nearest hit
	// target inside HIT_TOLERANCE_PX and emits pointClicked. mouseMoveEvent
	// changes the cursor to PointingHandCursor when over a target so the
	// affordance is discoverable. leaveEvent restores the default cursor when
	// the pointer exits the widget.
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:

	enum class Mode { Empty, Scatter, GroupedScatter, BoxPlot, Histogram, BarChart, Heatmap, LinePlot, EffectsPlot, Surface, PpcDiscrete, Facet, Scatter3D, Ridges };
	void renderScatter3D(QPainter &p, int left, int top, int pw, int ph);

	void renderPlot(QPainter &p, int w, int h);
	void renderLayout(QPainter &p, int w, int h);   // the same for the default text size
	int letterWidth() const;   // with the space after it; 0 without a letter
	// The limits of an axis of a panel, with the lines and notes of the user.
	std::optional<std::pair<double, double>> cellRange(const FacetCell &cell, bool vertical) const;
	// The lines and notes of the user, over the data. A null axis is not numeric.
	void drawReferences(QPainter &p, const Axis *x_axis, const Axis *y_axis, int left, int top, int pw, int ph) const;

	/// The groups in the legend of a faceted plot (null: none).
	const std::vector<QString> *facetLegendLabels() const;
	void renderScatter(QPainter &p, int left, int top, int pw, int ph,
	                    double xlo, double xhi, double ylo, double yhi);
	void renderGroupedScatter(QPainter &p, int left, int top, int pw, int ph);
	void renderPaths(QPainter &p, const QRectF &frame, const std::function<QPointF(double, double)> &position);
	bool namedPaths() const;   // a single panel whose groups have their name at the end of their path
	// The top left corner of a legend: at the top right of the plot, or for paths, in the corner that hides the least.
	// Likewise for effects plots with points.
	QPoint legendCorner(int left, int top, int pw, int ph, int width, int height) const;
	std::vector<QPointF> m_eff_marks;
	void renderBoxPlot(QPainter &p, int left, int top, int pw, int ph);
	void renderHistogram(QPainter &p, int left, int top, int pw, int ph);
	void renderRidges(QPainter &p, int left, int top, int pw, int ph);
	// The color of a level: that of the group with this number, or for ridgelines with more rows than the palette has
	// colors, a single color for all the rows that the user did not choose.
	int colorSlot(int index) const;
	const std::vector<QString> &ridgeLevels() const;
	static int ridgeLabelWidth(const QFontMetrics &fm, const std::vector<QString> &labels, int limit);
	void renderBarChart(QPainter &p, int left, int top, int pw, int ph);
	void renderHeatmap(QPainter &p, int left, int top, int pw, int ph);
	void renderLinePlot(QPainter &p, int left, int top, int pw, int ph);
	void renderPpcDiscrete(QPainter &p, int left, int top, int pw, int ph);
	void renderEffectsPlot(QPainter &p, int left, int top, int pw, int ph);
	void renderSurface(QPainter &p, int left, int top, int pw, int ph);
	void renderFacetGrid(QPainter &p, int left, int top, int pw, int ph);
	int colorBarSpace(const QFontMetrics &fm) const;
	void renderColorBar(QPainter &p, int left, int top, int height);
	QColor scaleColor(double value) const;
	QString scaleText(double value, int decimals) const;
	void renderTitle(QPainter &p, int left, int pw, int top);

	// The legend of the groups. It is inside the frame, at the top right, or if it is too large for that, in a strip on the
	// right, in several columns and with a smaller text if it has to. In a faceted plot, it is always in a strip.
	struct LegendEntry
	{
		QString label;
		std::function<void(QPainter &, int x, int y, int height)> sample;   // drawn at the left of a line of this height
	};
	struct LegendSection
	{
		std::vector<LegendEntry> entries;
		int sample_width = 10;
		int rows = 0;
	};
	struct Legend
	{
		LegendSection sections[2];   // the groups, then the levels of Style, under a line
		int text_size = 11;
		int line_gap = 2;
		int line_height = 0;
		int separator = 6;
		int opacity = 0;             // of the background, inside the frame (0: no box)
		bool framed = true;
		bool outside = false;
		// Set by arrangeLegend(). The sizes are those of the drawing before it is scaled.
		double scale = 1;
		int columns = 1;
		int column_width = 0;
		bool shortened = false;      // the names that are wider than a column
		QSize size;
		int width() const;
		int height() const;
	};
	Legend legend() const;   // that of the plot
	void arrangeLegend(Legend &legend, int pw, int ph) const;   // in a plot whose frame has this size without a strip
	void drawLegend(QPainter &p, int left, int top, int pw, int ph) const;
	Legend m_legend;         // of the plot being drawn
	int m_legend_space = 0;  // the room at the right of its frame for the legend
	void rebuildCache();

public:

	// ── Static helpers ─────────────────────────────────────────────────
	// Public so callers building FacetCell instances can pre-compute the
	// bins / boxes / group_data they need to populate each panel.

	/// secondary_levels, when given, fixes the secondary_index (hence the color) of these levels of style_groups;
	/// otherwise, and for other levels, they are numbered in first-seen order.
	static std::vector<BoxStats> computeBoxStats(const std::vector<QString> &groups,
	                                              const std::vector<double> &values,
	                                              const std::vector<intptr_t> &source_rows = {},
	                                              const std::vector<QString> &style_groups = {},
	                                              const std::vector<QString> &secondary_levels = {});
	static std::vector<HistBin> computeBins(const std::vector<double> &values, int nbins = 0);
	/// Compute shared bin edges from pooled values then partition by group,
	/// returning bins whose HistBin::group_counts is populated for the grouped
	/// overlay path. group_labels_out is filled with the unique group labels
	/// in first-seen order (after group_levels, when given, which must all be
	/// levels of groups) — pass it to FacetCell::bins users via the
	/// group_labels of the FacetedPlot.
	static std::vector<HistBin> computeGroupedBins(const std::vector<double> &values,
	                                                const std::vector<QString> &groups,
	                                                std::vector<QString> &group_labels_out,
	                                                int nbins = 0,
	                                                const std::vector<QString> &group_levels = {});
	static double quantile_sorted(const std::vector<double> &sorted, double p);
	/// color_levels and style_levels, when given, fix the color_index of these labels and the style_index of these
	/// levels of style_groups; otherwise, and for other levels, they are numbered in first-seen order.
	// Whether n values vary, given their mean and the sum of their squared deviations: beyond the rounding of the mean,
	// whatever their unit (an energy in Pa²·s can have an SD of 1e-9).
	static bool varies(double sum_sq, double mean, size_t n) { return sum_sq > 1e-28 * mean * mean * (double) n; }

	static std::vector<GroupData> buildGroups(const std::vector<QString> &labels,
	                                          const std::vector<double> &x,
	                                          const std::vector<double> &y,
	                                          double chi2_scale,
	                                          const std::vector<QString> &point_labels = {},
	                                          const std::vector<QString> &style_groups = {},
	                                          const std::vector<intptr_t> &source_rows = {},
	                                          const std::vector<QString> &color_levels = {},
	                                          const std::vector<QString> &style_levels = {});

	/// Draw a marker shape at (px, py) based on style_index.
	/// 0 = circle, 1 = triangle-up, 2 = diamond, 3 = square.
	static void drawMarker(QPainter &p, double px, double py, double r, int style_index);

private:

	Mode m_mode = Mode::Empty;

	// Scatter data
	std::vector<double> m_x;
	std::vector<double> m_y;
	std::vector<QString> m_point_labels; // per-point text labels for plain scatter (empty = draw circles)
	// Aligned 1:1 with m_x/m_y when click-to-source is enabled; empty otherwise.
	std::vector<intptr_t> m_source_rows;
	std::vector<double> m_point_values;   // aligned with m_x, or empty (see setPointValues)
	std::optional<ColorScale> m_color_scale;
	int m_color_bar_space = 0;            // the room at the right of the plot being drawn for its color bar
	int m_color_bar_bottom = 0;           // the bottom of the frame at whose right it is
	RefLine m_ref_line = RefLine::None;
	bool m_reverse_x = false;
	bool m_reverse_y = false;

	// Guide lines over a scatter plot (setGuideLines)
	std::vector<GuideLine> m_guide_lines;

	// Message drawn in place of an empty plot (showMessage).
	QString m_message;

	// Regression line overlay (scatter only)
	bool m_show_regression = false;
	double m_reg_intercept = 0;
	double m_reg_slope = 0;
	double m_reg_r2 = 0;

	// Grouped scatter data
	std::vector<GroupData> m_group_data;
	bool m_show_means = false;
	bool m_hist_bars = true;
	bool m_points_visible = true;
	QString m_font_family;
	double m_scale = 1;       // of the drawing, for the size of the text (see setTextStyle)
	QString m_letter;
	PlotReferences m_references;
	std::vector<eda::DensityRegion> m_contours;   // of the single scatter

	// 3D scatter (setScatter3DData): data, labels, and the view, which the user rotates by dragging.
	std::vector<Scatter3DGroup> m_s3_groups;
	QString m_s3_z_label;
	bool m_s3_reverse[3] = { false, false, false };
	bool m_s3_show_means = false;
	bool m_s3_show_legend = true;
	bool m_s3_show_ellipsoids = false;
	double m_s3_ellipsoid_scale = 0;
	static constexpr double S3_YAW = 0.55;     // initial view (radians): turned to show the depth axis...
	static constexpr double S3_PITCH = 0.35;   // ... and seen slightly from above
	double m_s3_yaw = S3_YAW;
	double m_s3_pitch = S3_PITCH;
	QPointF m_s3_press_pos;
	bool m_s3_pressed = false;
	bool m_s3_dragging = false;
	bool m_box_points = false;
	bool m_box_violins = false;
	bool m_show_ellipses = false;
	bool m_show_group_regression = false; // per-group OLS lines
	bool m_use_labels = false; // true when per-point text labels are active
	bool m_paths = false;      // the groups have paths (setPathData, or the panels of a faceted plot)
	QString m_path_caption;
	std::vector<QPointF> m_path_marks;   // positions covered by the paths and their names, which the legend avoids

	// Two-factor legend labels.
	// When m_style_labels is non-empty, the legend shows two sections:
	// color swatches for m_color_labels, and line-style samples for m_style_labels.
	std::vector<QString> m_color_labels;
	std::vector<QString> m_style_labels;

	// Box plot data
	std::vector<BoxStats> m_boxes;
	// Dodged-boxplot secondary group labels, indexed by secondary_index.
	// Empty when the boxplot has only the primary X-axis grouping.
	// When non-empty, the legend shows one entry per secondary level.
	std::vector<QString> m_box_secondary_labels;

	// Histogram data
	std::vector<HistBin> m_bins;
	// Grouped-histogram group labels, indexed by HistBin::group_counts position.
	// Empty when the histogram is single-series. When non-empty, the legend
	// shows one entry per group level and bins are rendered as overlaid
	// translucent fills with distinct stroke colors.
	std::vector<QString> m_hist_group_labels;

	// Density curve overlay(s) for histograms. Empty means no overlay.
	// Single-series histograms get a single curve (color_index == -1 →
	// default fill); grouped histograms get one curve per group, each
	// using GROUP_PALETTE[color_index] matching the matching bin fill.
	// m_show_density is kept as a quick "render anything?" flag, equal to
	// !m_density_curves.empty().
	bool m_show_density = false;
	std::vector<DensityCurve> m_density_curves;

	// Ridgelines (setRidgeData). In a panel, the rows may be some of the levels.
	std::vector<Ridge> m_ridges;
	std::vector<QString> m_ridge_rows;
	int m_ridge_label_width = 0;   // the room for the names of the rows, in a panel

	// Fixed Y-axis ticks (empty = auto-compute via nice_tick)
	std::vector<double> m_fixed_y_ticks;

	// Bar chart data
	std::vector<QString> m_bar_labels;
	std::vector<int> m_bar_counts;
	// Grouped (dodged) bar chart. m_bar_grouped_counts[g][c] is the count for
	// the g-th group in the c-th category; m_bar_group_labels[g] is the legend
	// label for the g-th group. Both empty when the bar chart is single-series.
	std::vector<std::vector<int>> m_bar_grouped_counts;
	std::vector<QString> m_bar_group_labels;
	// Bars of values with optional error bars (setBarValueData); when set,
	// they are drawn instead of the counts above.
	std::vector<std::vector<double>> m_bar_values;
	std::vector<std::vector<double>> m_bar_err_lo;
	std::vector<std::vector<double>> m_bar_err_hi;
	QString m_bar_caption;
	std::vector<double> m_bar_reference_lines;
	BarLayout m_bar_layout = BarLayout::Dodge;

	// Heatmap data (Mode::Heatmap).
	// m_heatmap_values[r][c] is the value for row r (y level) and column c
	// (x level), NaN if the cell is empty. m_heatmap_x_labels indexes the
	// columns; m_heatmap_y_labels indexes the rows.
	std::vector<QString> m_heatmap_x_labels;
	std::vector<QString> m_heatmap_y_labels;
	std::vector<std::vector<double>> m_heatmap_values;

	// Line plot data (multiple curves)
	std::vector<LineCurve> m_line_curves;

	// Posterior-predictive discrete plot data (bar + interval + marker series)
	std::vector<PpcBarPoint> m_ppc_points;
	bool m_ppc_integer_ticks = false;

	// Effects plot data (one or more curves, each with its own x/fit/CI bounds)
	std::vector<EffectsCurve> m_eff_curves;
	std::vector<QString> m_eff_color_labels;  // with styles: the two sections of the legend
	std::vector<QString> m_eff_style_labels;
	std::vector<QString> m_eff_level_labels;  // empty for numeric focal
	QString m_eff_caption;
	bool m_eff_show_ci = true;   // when false, ribbons / error bars are suppressed
	bool m_eff_show_legend = true; // suppressed automatically when many curves

	// Surface plot data (Mode::Surface): grid coordinates, one z field per
	// panel, the colour-bar title and whether to draw the colour bar. The
	// caption is shared with the effects plot (m_eff_caption).
	std::vector<double> m_surf_x;
	std::vector<double> m_surf_y;
	std::vector<SurfacePanel> m_surf_panels;
	QString m_surf_z_label;
	bool m_surf_show_colorbar = true;

	// ── Faceted plot state ──
	//
	// Active when m_mode == Mode::Facet. m_facet_cells holds the per-panel
	// data; m_facet_inner_mode dispatches to the right renderer for each
	// panel.
	//
	// While renderFacetGrid iterates cells, it swaps each cell's data into
	// the matching member fields (m_bins / m_boxes / m_x / m_y / m_group_data
	// / m_bar_*) so the existing renderHistogram / renderBoxPlot / etc. can
	// be reused. m_facet_render_active flags this inner pass so the inner
	// renderers suppress per-panel title (we use m_facet_panel_title instead)
	// and skip the per-panel legend (one grid-level legend is drawn last).
	// m_forced_xrange / m_forced_yrange are read by the inner renderers in
	// lieu of computing ranges from data — same idea as m_fixed_y_ticks.
	std::vector<FacetCell> m_facet_cells;
	FacetInnerMode m_facet_inner_mode = FacetInnerMode::Histogram;
	bool m_facet_separate_y = false;
	int m_facet_columns = 0;   // table of panels (see FacetedPlot::columns)
	std::vector<QString> m_facet_column_labels;
	std::vector<QString> m_facet_row_labels;
	std::vector<QString> m_facet_row_names;

	// Grid-level legend labels: only the matching one is populated based on
	// the inner mode. Empty otherwise.
	std::vector<QString> m_facet_hist_group_labels;
	std::vector<QString> m_facet_ridge_levels;
	std::vector<QString> m_facet_box_secondary_labels;
	std::vector<QString> m_facet_box_categories;   // the X categories of every panel, see FacetedPlot::categories
	std::vector<QString> m_facet_bar_group_labels;
	std::vector<QString> m_facet_color_labels;
	std::vector<QString> m_facet_style_labels;

	// Heatmap facet shared state. Every panel uses the same X/Y level lists,
	// so that the cells line up across panels.
	std::vector<QString> m_facet_heatmap_x_labels;
	std::vector<QString> m_facet_heatmap_y_labels;

	// EffectsPlot facet shared state. Categorical focal-level labels (the
	// X-axis tick labels — typically the levels of the X variable for a
	// proportion plot); curve labels (the per-Group legend entries). The
	// grid-level legend uses curve labels via the existing color-swatch
	// legend path.
	std::vector<QString> m_facet_eff_level_labels;
	std::vector<QString> m_facet_eff_curve_labels;

	// Inner-pass state set by renderFacetGrid before swapping data into
	// member fields and calling an inner renderer.
	bool m_facet_render_active = false;
	QString m_facet_panel_title;
	bool m_x_tick_labels = true;   // whether the panel has them (see FacetedPlot::columns)
	bool m_y_tick_labels = true;
	// How far the names of the X categories may stick out of the frame, in pixels, without reaching the next panel.
	double m_category_label_margin = 1e9;

	// Forced X/Y range escape hatches honored by the inner renderers in
	// faceted mode (and any future caller that needs comparable axes across
	// independent draws). When set, the renderer uses these instead of
	// computing the range from data. Reset to nullopt outside of facet
	// rendering. Apply to histograms / scatter / grouped scatter for X;
	// all of them for Y.
	std::optional<std::pair<double, double>> m_forced_xrange;
	std::optional<std::pair<double, double>> m_forced_yrange;

	// Persistent user-supplied range overrides (set via setForcedXRange /
	// setForcedYRange). Separate from m_forced_xrange/yrange because those
	// are scratch state that renderFacetGrid mutates on each draw; the user
	// overrides need to survive the inner-pass restore.
	std::optional<std::pair<double, double>> m_user_xrange;
	std::optional<std::pair<double, double>> m_user_yrange;

	// User override for the panel-per-row count in faceted layouts. 0 means
	// auto (the default cap of 4 applies). Used by renderFacetGrid via the
	// facet_layout helper.
	int m_facet_ncols_override = 0;

	AxisScale m_x_scale = AxisScale::Linear;
	AxisScale m_y_scale = AxisScale::Linear;

	// Shared
	QString m_x_label;
	QString m_y_label;
	QString m_title;

	QPixmap m_cache;
	PlotColors m_colors;
	bool m_cache_valid = false;

	// Click-to-source hit cache. Populated during rebuildCache (which sets
	// m_collect_hits true around the renderPlot call); never populated by
	// export path (figure()) since they render at different scales.
	// Mouse handlers gate on m_cache_valid before consulting the cache.
	std::vector<HitTarget> m_hit_targets;
	bool m_collect_hits = false;

	// Tracks whether the cursor is currently over a hit target so we only
	// call setCursor() on transitions, not on every mouseMove. Also keeps
	// non-pickable plots (Diagnostics, Effects) from churning the cursor.
	bool m_hover_on_target = false;

	// Tracks of an effects plot (see EffectsTrace) as drawn on screen, for
	// hovering and clicking. Populated with the hit targets, in rebuildCache.
	struct TrackHit
	{
		std::vector<QPolygonF> lines;  // the drawn line, in widget pixels: one piece on each side of a gap
		QRectF bounds;                 // its bounding box, for a quick test
		std::vector<QPointF> points;   // the data points, with their rows
		std::vector<intptr_t> rows;    // empty: the track is not a link to the data
		QColor color;
		QString label;
	};
	std::vector<TrackHit> m_track_hits;
	int m_hover_track = -1;   // index in m_track_hits of the highlighted track
	int findTrack(const QPointF &pos) const;
	void setHoverTrack(int index, const QPoint &global_pos);

	bool m_eff_smooth = false;

	bool m_loess_on = false;
	double m_loess_span = 0.75;
	eda::LoessCurve m_loess_single;   // fit of m_x / m_y (single scatter)
	bool m_loess_single_done = false;
	// The fit of xs/ys, computed into `curve` unless `done`.
	const eda::LoessCurve &loessOf(const std::vector<double> &xs, const std::vector<double> &ys,
	                               eda::LoessCurve &curve, bool &done) const;
	void drawLoess(QPainter &p, const eda::LoessCurve &curve, QColor color,
	               const std::function<double(double)> &toX, const std::function<double(double)> &toY) const;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLOT_WIDGET_HPP
