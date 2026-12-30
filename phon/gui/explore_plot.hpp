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
#include <optional>
#include <vector>
#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <phon/array.hpp>
#include <phon/string.hpp>
#include <phon/application/dataset.hpp>
#include <phon/gui/eda_bars.hpp>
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
	int facet_ncols = 0;        // 0 = auto (default cap of 4)
	PlotColors colors;          // chosen in a dialog of its own

	bool isEmpty() const
	{
		return title.isEmpty() && x_label.isEmpty() && y_label.isEmpty()
		    && !x_min.has_value() && !x_max.has_value()
		    && !y_min.has_value() && !y_max.has_value()
		    && facet_ncols == 0 && colors.isDefault();
	}
	void clear()
	{
		title.clear(); x_label.clear(); y_label.clear();
		x_min.reset(); x_max.reset();
		y_min.reset(); y_max.reset();
		facet_ncols = 0;
		colors = PlotColors();
	}
};

// A plot of the Explore tab: its type, the columns in its variable slots (empty: none) and its options. The defaults
// are those of the tab.
struct ExploreSpec
{
	ExplorePlotType type = ExplorePlotType::Auto;

	// Variable slots. z is the third formant of the 3D formant chart.
	QString x, y, z;
	QString group, facet, pool, style, label, series;

	// Histogram: bins (0 = automatic; also the time bins of a trajectory), "bars", "both" (bars and density curves)
	// or "density", and the bandwidth factor of the density curves.
	int bins = 0;
	QString hist_show = QStringLiteral("bars");
	double bandwidth = 1.0;

	// Scatter: regression line, LOESS and its span, reversed axes ("Formant chart" check box).
	bool regression = false;
	bool loess = false;
	double span = 0.75;
	bool formant = false;

	// Scatter, formant chart and boxplot: means; scatter and formant chart: ellipses and their level (in %).
	bool means = false;
	bool ellipses = false;
	int ellipse_level = 68;

	// Formant chart, and the view of the 3D chart (radians; NaN: the plot's current view).
	FormantPair formant_pair = FormantPair::F1F2;
	FormantScale formant_scale = FormantScale::Hz;
	double yaw = std::nan("");
	double pitch = std::nan("");

	// Trajectory: alignment of the tracks, whether they are drawn and smoothed, and the central line: "mean",
	// "median" or "" (none).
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
	bool formant_pair_label = false, formant_pair_combo = false;
	bool scale_label = false, scale_combo = false;
	bool z_slot_label = false, z_combo = false;
	bool span_label = false, span_spin = false;

	QString bins_spin_tooltip;
	QString mean_check_tooltip;
	QString ellipse_check_text;
	QString ellipse_check_tooltip;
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

	// Whether a name is that of a virtual column of the tab.
	static bool isVirtualColumn(const QString &name);

private:

	struct EdaTrajectoryData
	{
		eda::TrajectoryResult result;
		std::vector<QString> facet_levels;
		std::vector<QString> group_levels;
	};

	struct EdaBarData
	{
		eda::BarResult result;
		std::vector<QString> categories;
		std::vector<QString> facet_levels;
		std::vector<QString> group_levels;
	};

	bool isColumnNumeric(const String &col_name) const;
	bool isColumnBinary(const String &col_name) const;
	void edaNumericTypes(ExplorePlotType ptype, const String &x_name, bool has_y, const String &y_name,
	                     bool &x_numeric, bool &y_numeric) const;
	EdaTrajectoryData computeEdaTrajectories(const std::function<double(intptr_t)> &xn,
	                                         const std::function<double(intptr_t)> &yn,
	                                         intptr_t g_col, intptr_t f_col) const;
	EdaBarData computeEdaBars(const std::function<String(intptr_t)> &xc, const std::function<double(intptr_t)> *yn,
	                          intptr_t g_col, intptr_t f_col) const;
	bool edaDensityWanted() const;
	bool edaDensityOnly() const;
	eda::ErrorBar edaErrorBar() const { return m_spec.error_bar; }
	QString edaErrorBarCaption() const;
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
	QStringList m_level_variables;
	ExploreControls m_ctl;
	ExplorePlotType m_drawn_type = ExplorePlotType::Auto;
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_EXPLORE_PLOT_HPP
