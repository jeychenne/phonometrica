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
 * Created: 10/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the plots of the Explore tab, built from a plain description of the plot (ExploreSpec) rather than from   *
 * the tab's widgets, so that the tab and the plot() script function draw them with the same code. ExplorePlotter     *
 * draws a spec into a PlotWidget, computes the summary table, and says which of the tab's choices apply to it.        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EXPLORE_PLOT_HPP
#define PHONOMETRICA_GUI_EXPLORE_PLOT_HPP

#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <vector>
#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <phon/array.hpp>
#include <phon/string.hpp>
#include <phon/application/dataset.hpp>
#include <phon/gui/eda_bars.hpp>
#include <phon/gui/eda_logistic.hpp>
#include <phon/gui/eda_proportion.hpp>
#include <phon/gui/eda_path.hpp>
#include <phon/gui/eda_table.hpp>
#include <phon/gui/eda_trajectory.hpp>
#include <phon/gui/level_order.hpp>
#include <phon/gui/plot_widget.hpp>

namespace phonometrica {

class DataTable;

// "Name (unit)", or the name alone when there is no unit: the title of an axis.
QString withUnit(const QString &name, const QString &unit);

// The entries of the Plot menu of the Explore tab, in the order of the menu's item data.
enum class ExplorePlotType
{
	Auto = 0,
	Histogram,
	BarChart,
	BoxPlot,
	Scatter,
	FormantChart,
	Heatmap,
	Proportion,
	Trajectory,
	Means
};

// Formant chart: the scale of the frequencies, and the formants on the axes (X across, Y up): F2 × F1 (the vowel
// chart), F2 × F3, or F2 × F1 with F3 in depth.
enum class FormantScale { Hz, Bark, Erb };
enum class FormantPair { F1F2, F2F3, F1F2F3 };

// What the Customize dialog overrides. Empty strings, unset optionals and 0 mean "use the computed default".
struct ExploreCustomization
{
	QString title;
	QString x_label;
	QString y_label;
	std::optional<double> x_min;
	std::optional<double> x_max;
	std::optional<double> y_min;
	std::optional<double> y_max;
	std::optional<double> color_min;   // the limits of the color scale
	std::optional<double> color_max;
	int facet_ncols = 0;        // 0 = auto (default cap of 4)
	PlotColors colors;          // chosen in a dialog of its own

	bool isEmpty() const
	{
		return title.isEmpty() && x_label.isEmpty() && y_label.isEmpty()
		    && !x_min.has_value() && !x_max.has_value()
		    && !y_min.has_value() && !y_max.has_value()
		    && !color_min.has_value() && !color_max.has_value()
		    && facet_ncols == 0 && colors.isDefault();
	}
	void clear()
	{
		title.clear(); x_label.clear(); y_label.clear();
		x_min.reset(); x_max.reset();
		y_min.reset(); y_max.reset();
		color_min.reset(); color_max.reset();
		facet_ncols = 0;
		colors = PlotColors();
	}
};

// A plot of the Explore tab: its type, the columns in its variable slots (empty: none) and its options. The defaults
// are those of the tab.
struct ExploreSpec
{
	ExplorePlotType type = ExplorePlotType::Auto;

	// Variable slots. z is the third formant of the 3D formant chart. pool is the unit (e.g. the speaker) over which the
	// observations are averaged first, so that the plot shows the units and their statistics; style, with group, is a
	// second grouping variable (shape of the points, type of the lines). path (formant chart) is the time, or a variable
	// such as the decade, along which the mean position of each group is followed. color (scatter plot, formant chart and
	// trajectory, without group) is a numeric variable shown by the color of the points or of the tracks.
	QString x, y, z;
	QString group, facet, pool, style, label, series, path, color;

	// Histogram: bins (0 = automatic; also the time bins of a trajectory, and those of a proportion with a numeric X), "bars", "both" (bars and density curves)
	// or "density", and the bandwidth factor of the density curves.
	int bins = 0;
	QString hist_show = QStringLiteral("bars");
	double bandwidth = 1.0;

	// Scatter: regression line, LOESS and its span, reversed axes ("Formant chart" check box).
	bool regression = false;
	bool loess = false;
	double span = 0.75;
	bool formant = false;

	// Proportion with a numeric X: a logistic curve for each group.
	bool logistic = false;

	// Scatter, formant chart and boxplot: means; scatter and formant chart: ellipses and their level (in %).
	bool means = false;
	bool ellipses = false;
	int ellipse_level = 68;

	// Heatmap: what the cells show, and for means, the variable that is averaged.
	eda::CellValue cells = eda::CellValue::Count;
	QString value;

	// Formant chart, and the view of the 3D chart (radians; NaN: the plot's current view).
	FormantPair formant_pair = FormantPair::F1F2;
	FormantScale formant_scale = FormantScale::Hz;
	double yaw = std::nan("");
	double pitch = std::nan("");

	// Trajectory: alignment of the tracks, whether they are drawn and smoothed, and the central line: "mean",
	// "median" or "" (none). With pool, the tracks are those of its levels, in means and proportions too. The paths of a
	// formant chart have the same options, but they are not smoothed.
	eda::TimeAlignment align = eda::TimeAlignment::AsIs;
	bool tracks = true;
	bool smooth = true;
	QString centre = QStringLiteral("mean");

	// Bar charts: the layout of bars of counts, and the error bars of means (also of the Means plot).
	PlotWidget::BarLayout bar_layout = PlotWidget::BarLayout::Dodge;
	eda::ErrorBar error_bar = eda::ErrorBar::CI;

	// Boxplot.
	bool points = false;
	bool violins = false;

	// The order of the levels of the categorical variables, whatever their slot (default: the order of the data).
	LevelOrders order;

	ExploreCustomization custom;
};

// Which of the Explore tab's choices apply to the plot of a spec (a choice that does not apply is hidden), with the
// texts that depend on the plot. One field per widget of the tab's strip of choices.
struct ExploreControls
{
	bool bins_label = false, bins_spin = false;
	bool regline_check = false;
	bool hist_show_label = false, hist_show_combo = false;
	bool bw_label = false, bw_slider = false, bw_spin = false;
	bool group_label = false, group_combo = false;
	bool pool_label = false, pool_combo = false;
	bool style_label = false, style_combo = false;
	bool label_label = false, label_combo = false;
	bool path_label = false, path_combo = false;
	bool color_label = false, color_combo = false;
	bool color_limits = false;   // the plot has a color scale, whose limits can be chosen
	bool cells_label = false, cells_combo = false;
	bool value_label = false, value_combo = false;
	bool facet_label = false, facet_combo = false;
	bool mean_check = false;
	bool ellipse_check = false, ellipse_spin = false;
	bool formant_check = false;
	bool series_label = false, series_combo = false;
	bool align_label = false, align_combo = false, align_combo_enabled = true;
	bool tracks_check = false, tracks_check_enabled = true;
	bool smooth_check = false;
	bool centre_label = false, centre_combo = false;
	bool bar_layout_label = false, bar_layout_combo = false;
	bool errbar_label = false, errbar_combo = false;
	bool points_check = false, violin_check = false;
	bool loess_check = false;
	bool logistic_check = false;
	bool formant_pair_label = false, formant_pair_combo = false;
	bool scale_label = false, scale_combo = false;
	bool z_slot_label = false, z_combo = false;
	bool span_label = false, span_spin = false;

	QString bins_spin_tooltip;
	QString mean_check_tooltip;
	QString ellipse_check_text;
	QString ellipse_check_tooltip;
	QString tracks_check_tooltip;
	QString centre_combo_tooltip;
};

// The summary table under the plot: its column headers, its rows (as displayed), and the number of leading key
// columns (facet, group, level...), which are text; the other columns are statistics.
struct ExploreSummary
{
	QStringList headers;
	std::vector<QStringList> rows;
	int key_count = 0;

	bool isEmpty() const { return rows.empty(); }
};

// The summary table as a dataset: the statistics are numbers, as displayed.
Handle<Dataset> summaryDataset(const ExploreSummary &table);

class ExplorePlotter final
{
	// Same translation context as the tab, whose texts these are.
	Q_DECLARE_TR_FUNCTIONS(AnalysisView)

public:

	// The values of a virtual column of the tab ("(fitted)", "(residuals)", "(scaled residuals)"), one cell per row
	// of the data, or an empty array if it cannot be computed.
	using VirtualColumns = std::function<Array<String>(const QString &name)>;

	// `data` may be null (nothing is drawn).
	ExplorePlotter(const ExploreSpec &spec, const DataTable *data, VirtualColumns virtual_columns = {});

	// Draw the plot into `plot`, and work out the hint and the choices that apply.
	void render(PlotWidget *plot);

	// The summary table of the plot (empty if there is no plot).
	ExploreSummary summary() const;

	// Why the variables do not make a plot of the chosen type ("Histogram needs a numeric X."), or empty. Set by
	// render().
	const QString &hint() const { return m_hint; }

	// A remark about a plot that is drawn (more styles than line types...), or empty. Set by render().
	const QString &note() const { return m_note; }

	// The choices of the tab that apply to the plot. Set by render().
	const ExploreControls &controls() const { return m_ctl; }

	// The type of plot drawn: the type of the spec, or the one Auto picked. Auto if nothing was drawn.
	ExplorePlotType drawnType() const { return m_drawn_type; }

	// The number of rows of the data that the plot uses: those with a value for each of its variables (a number for
	// those it reads as numbers). After render(); 0 if nothing was drawn.
	intptr_t drawnRowCount() const;

	// The columns whose levels the plot shows (on an axis, in the legend or as panels). After render().
	const QStringList &levelVariables() const { return m_level_variables; }

	// Whether a column of the data holds numbers (its first non-empty values parse as numbers).
	static bool columnIsNumeric(const DataTable *data, const String &name);

	// Remove the options that do not apply to the plot. From any plot: the color scale of the points if it has groups, and
	// the options of heatmaps if it is not one. From a formant chart the options of its paths that do not apply to them: all of them without a path; those of
	// the time if the path follows the levels of a categorical variable; the tracks if there is nothing to draw them from.
	// Remove from a plot of proportions the bins and the logistic curve if X is not a number.
	static void cleanOptions(ExploreSpec &spec, const DataTable *data);

	// The type of plot that Auto draws with the variables of a spec, or the type of the spec.
	static ExplorePlotType effectiveType(const ExploreSpec &spec, const DataTable *data);

	// Whether the X of a plot of proportions is read as a number: a numeric column other than a 0/1 one, or a virtual column.
	static bool proportionIsNumeric(const DataTable *data, const QString &x);

	// Whether a name is that of a virtual column of the tab.
	static bool isVirtualColumn(const QString &name);

private:

	// A curve (or a series of bars) of a plot: a level of Group, and one of Style when it is used (-1 otherwise). Without
	// Group, there is a single curve of group 0.
	struct EdaCurve { int group = 0; int style = -1; };

	// The levels of the variables of a plot that summarizes the observations. The curves are the second index of the
	// cells computed by the eda functions, and the levels of Pool by are their units.
	struct EdaLevels
	{
		std::vector<EdaCurve> curves;
		std::vector<QString> facet_levels;
		std::vector<QString> group_levels;
		std::vector<QString> style_levels;
		std::vector<QString> pool_levels;
	};

	struct EdaTrajectoryData : EdaLevels
	{
		eda::TrajectoryResult result;
		std::vector<double> colors;                      // Color by: the value of each row
		std::vector<std::map<int, double>> unit_colors;  // and of each unit, by facet
		// The value of a track on the color scale, NaN without one.
		double colorOf(const eda::TrajectoryTrace &trace, size_t facet) const;
	};

	struct EdaTableData : EdaLevels
	{
		eda::TableResult result;
		std::vector<QString> rows, columns;   // the levels of Y and of X
		bool percent = false;                 // the means are proportions
		// The value of a cell as the plot shows it, NaN if it has no observation.
		double value(const eda::TableCell &cell, eda::CellValue kind) const;
	};

	struct EdaPathData : EdaLevels
	{
		eda::PathResult result;
		std::vector<intptr_t> rows;         // the rows used
		std::vector<QString> path_levels;   // if the variable of the path is categorical
		bool categorical = false;
	};

	struct EdaBarData : EdaLevels
	{
		eda::BarResult result;
		std::vector<QString> categories;
	};

	struct EdaProportionData : EdaLevels
	{
		eda::BinaryValues binary;   // the plot is empty if it is not valid
		eda::ProportionResult result;
		std::vector<QString> categories;
	};

	struct EdaRateData : EdaLevels
	{
		eda::BinaryValues binary;   // the plot is empty if it is not valid
		eda::RateResult result;
	};

	// The columns of the grouping variables of a plot, -1 for those that are not used.
	struct EdaColumns { intptr_t group = -1, facet = -1, style = -1, pool = -1, color = -1; };

	bool isColumnNumeric(const String &col_name) const;
	bool isColumnBinary(const String &col_name) const { return columnIsBinary(m_data, col_name); }
	static bool columnIsBinary(const DataTable *data, const String &col_name);
	void edaNumericTypes(ExplorePlotType ptype, const String &x_name, bool has_y, const String &y_name,
	                     bool &x_numeric, bool &y_numeric) const;
	// Number the levels of a categorical variable, among the rows in use (all of them if `used` is empty), in the order in
	// which they are shown. The rows without a value or not in use get -1.
	void indexLevels(const QString &variable, const std::function<String(intptr_t)> &cell, const std::vector<bool> &used,
	                 std::vector<int> &index, std::vector<QString> &labels) const;
	// Number the curves (combinations of Group and Style that exist in the rows in use): the curve of each row.
	void indexCurves(const EdaColumns &cols, const std::vector<bool> &used, std::vector<int> &index, EdaLevels &out) const;
	EdaTrajectoryData computeEdaTrajectories(const std::function<double(intptr_t)> &xn,
	                                         const std::function<double(intptr_t)> &yn, const EdaColumns &cols) const;
	// The paths of a formant chart (pathColumn() >= 0).
	EdaPathData computeEdaPaths(const std::function<double(intptr_t)> &xn, const std::function<double(intptr_t)> &yn,
	                            const EdaColumns &cols) const;
	// The number of each row's series (see hasSeries()), or nothing. The Series column is optional.
	std::vector<intptr_t> seriesIds(bool use_column) const;
	// The column of Path by, or -1 if the plot has no paths.
	intptr_t pathColumn() const;
	EdaBarData computeEdaBars(const std::function<String(intptr_t)> &xc, const std::function<double(intptr_t)> *yn,
	                          const EdaColumns &cols) const;
	EdaProportionData computeEdaProportions(const std::function<String(intptr_t)> &xc,
	                                        const std::function<double(intptr_t)> &yn, const EdaColumns &cols) const;
	// Proportions with a numeric X.
	EdaRateData computeEdaRates(const std::function<double(intptr_t)> &xn, const std::function<double(intptr_t)> &yn,
	                            const EdaColumns &cols) const;
	// The table behind a heatmap.
	EdaTableData computeEdaTable(const std::function<String(intptr_t)> &xc, const std::function<String(intptr_t)> &yc,
	                             const EdaColumns &cols) const;
	// The column of Color by if it applies to this type of plot with the other choices, or -1.
	intptr_t colorColumn(ExplorePlotType type) const;
	// The column of the means of a heatmap, or -1.
	intptr_t valueColumn() const;
	// Give the plot a color scale over these values, or within the limits chosen by the user.
	void setColorScale(double lo, double hi, const QString &label, PlotWidget::ColorScale::Kind kind, bool from_zero);
	// The name of a column with its unit.
	QString nameWithUnit(const QString &name) const;
	// The columns of the grouping variables that apply to a type of plot which summarizes the observations.
	EdaColumns edaColumns(ExplorePlotType type) const;
	// "20 levels of Speaker"
	QString edaPoolText(const EdaLevels &levels) const;
	// The label of the line of a unit: its name, and those of its group and style.
	QString edaUnitLabel(const EdaLevels &levels, int unit, const EdaCurve &curve) const;
	// The label of the track of a series: its Series value, or the file and start time of its match, then its group and style.
	QString edaTrackLabel(const EdaLevels &levels, intptr_t row, const EdaCurve &curve) const;
	// A remark if there are more styles than types of lines.
	void checkStyleCount(const EdaLevels &levels);
	bool edaDensityWanted() const;
	bool edaDensityOnly() const;
	eda::ErrorBar edaErrorBar() const { return m_spec.error_bar; }
	QString edaErrorBarCaption(bool pooled, const EdaLevels &levels) const;
	QString edaTrajectoryTimeLabel(const QString &x_name) const;
	FormantScale formantScale() const;
	bool hasSeries() const;
	Array<String> buildVirtualEdaCells(const QString &name) const;
	void setHint(const QString &msg) { m_hint = msg; }
	// The levels of a variable, given in the order of the data, in the order in which they are shown.
	std::vector<QString> arrange(const QString &variable, const std::vector<QString> &levels) const
	{ return arrangeLevels(m_spec.order, variable, levels); }
	// The levels found in `values` in the order chosen for the variable, or nothing if it has the default order.
	std::vector<QString> chosenOrder(const QString &variable, const std::vector<QString> &values) const;
	void computeSummary(ExploreSummary &result) const;

	ExploreSpec m_spec;
	const DataTable *m_data;
	VirtualColumns m_virtual_columns;

	// The X and Y variables as the plot reads them: a boxplot of a single variable may be requested through Y alone,
	// which is then read as X.
	QString m_x, m_y;

	PlotWidget *m_plot = nullptr;
	QString m_hint;
	QString m_note;
	QStringList m_level_variables;
	ExploreControls m_ctl;
	ExplorePlotType m_drawn_type = ExplorePlotType::Auto;
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_EXPLORE_PLOT_HPP
