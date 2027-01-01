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
 * Purpose: the plot() script function and the Plot values it returns. A data plot is a plot of the Explore tab (an   *
 * ExploreSpec over a data table); a model plot is a plot of the Effects or Diagnostics tab of an analysis. A Plot is *
 * shown with view(), written to a file with export_figure() and its summary printed with summarize(). The functions  *
 * also turn a plot back into the plot() call that makes it (Copy as script in the analysis view).                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_PLOT_SCRIPT_HPP
#define PHONOMETRICA_GUI_PLOT_SCRIPT_HPP

#include <functional>
#include <phon/runtime.hpp>
#include <phon/statistics/model.hpp>
#include <phon/application/data_table.hpp>
#include <phon/application/dataset.hpp>
#include <phon/gui/explore_plot.hpp>
#include <phon/gui/model_plot.hpp>

namespace phonometrica {

// The value returned by plot() (the script class "Plot").
struct ScriptPlot
{
	// A plot of the data (Explore tab) or of a model (Effects and Diagnostics tabs).
	bool is_model_plot = false;

	ExploreSpec spec;           // data plot
	Handle<DataTable> data;     // data plot

	ModelPlotSpec model_spec;   // model plot
	Handle<stats::Model> model; // model plot

	// Read-only fields of the script value.
	String kind;                // the kind drawn ("auto" resolved)
	String formula;             // data plot: the formula given
	intptr_t nobs = 0;          // rows drawn
	intptr_t missing = 0;       // rows of the data left out
	String title, xlab, ylab;   // the labels as drawn
	ExploreSummary summary;     // the summary table

	// p.summary as a Dataset, made on first access.
	Handle<Dataset> summary_dataset;
};

// Register the class Plot and the functions plot(), view(), summarize() and export_figure() on plots. `view` shows a
// plot in an analysis view of the GUI.
void registerPlotFunctions(Runtime &rt, std::function<void(const ScriptPlot &)> view);

// Give a plot of a model its title, labels, limits, lines and notes. Its colors and its font are those of the analysis view.
void applyModelCustomization(PlotWidget *plot, const ExploreCustomization &custom);

// The plot() call that makes the Explore plot of `spec` on a data table named `data` in the script, e.g.
// plot("F1 ~ F2", ds, "formant", group = "vowel"). Options at their default are left out.
QString exploreSpecToScript(const ExploreSpec &spec, const QString &data);

// The same for a model plot of a model named `model`, fitted on `data`: plot(m, data, "qq").
QString modelPlotSpecToScript(const ModelPlotSpec &spec, const QString &model, const QString &data);

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_PLOT_SCRIPT_HPP
