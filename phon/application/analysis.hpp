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
 * Purpose: an Analysis holds a reference to a DataTable (concordance or dataset) and a collection of fitted models.   *
 *          Serialized as XML (.phon-analysis). The source DataTable is referenced by path.                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ANALYSIS_HPP
#define PHONOMETRICA_ANALYSIS_HPP

#include <vector>
#include <map>
#include <phon/application/data_table.hpp>
#include <phon/statistics/model.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/statistics/fitting.hpp>

namespace phonometrica {

class Analysis : public Document
{
public:

	String class_name() const override { return "Analysis"; }

	// Create a new analysis from a data source (no path yet — must be saved).
	Analysis(Directory *parent, Handle<DataTable> source);

	// Load an existing analysis from file.
	Analysis(Directory *parent, const String &path);

	// The source data (may be null if source file is missing).
	DataTable *data() { return m_source.get(); }
	const DataTable *data() const { return m_source.get(); }
	Handle<DataTable> source() const { return m_source; }
	bool has_source() const { return m_source != nullptr; }

	// The source path (always available, even if source is missing).
	const String &source_path() const { return m_source_path; }

	// The version of Phonometrica that wrote the file from which the analysis was loaded, or that last saved it;
	// empty for an analysis that was never saved, and for a file written before version 1.0.
	const String &file_version() const { return m_file_version; }

	// Fit a model using the given formula and family. Adds it to the model list.
	// Returns the index (0-based) of the newly fitted model.
	// If priors is non-null, Bayesian estimation is used; null means frequentist.
	// If opts is non-null and priors is null, opts.method (ML vs REML) is honoured.
	// Throws if source is unavailable.
	int fit(const String &formula_str, const String &family = "gaussian",
	        stats::FittingCallback progress = nullptr,
	        const stats::PriorSpec *priors = nullptr,
	        int max_iter = 200,
	        const stats::FitOptions *opts = nullptr);

	// Refit the model at `index` in place, overwriting it with a freshly-fit
	// model rebuilt from the model's own stored specification (formula, family,
	// estimation mode, and priors when Bayesian). max_iter is a fitter ceiling,
	// not part of the model's identity, so it is passed in. The model's user
	// label (set via Rename) is preserved across refits. Throws if `index` is
	// out of range or if the source is unavailable. The original model is
	// preserved on failure: m_models[index] is overwritten only after the new
	// fit succeeds.
	void refit(int index,
	           stats::FittingCallback progress = nullptr,
	           int max_iter = 200);

	// Number of fitted models.
	int model_count() const { return (int)m_models.size(); }

	// Access a model by index (0-based).
	const stats::Model &model(int index) const { return m_models[index]; }
	stats::Model &model(int index) { return m_models[index]; }

	// Add a model fitted elsewhere (e.g. by fit() in a script) on the source data. Returns its index (0-based).
	int add_model(stats::Model model);

	// Consider the analysis saved as it is: one opened only to show data or a model fitted elsewhere (view() in
	// scripts) has nothing to save until the user changes it.
	void set_unmodified() { m_modified = false; m_content_modified = false; }

	// Remove a model by index.
	void remove_model(int index);

	// All available column headers from the source data.
	// Returns empty array if source is unavailable.
	Array<String> column_names() const;

	// ── Coding of factors: reference levels and contrasts ───────────

	// Set a custom reference level for a categorical variable.
	void set_reference_level(const String &variable, const String &level);

	// Remove the custom reference level for a variable (revert to default alphabetical).
	void clear_reference_level(const String &variable);

	// Return the custom reference level for a variable, or empty string if default.
	String reference_level(const String &variable) const;

	// All user-specified reference levels.
	const std::map<String, String> &reference_levels() const { return m_coding.reference_levels; }

	// Choose sum contrasts for a categorical variable, or treatment contrasts (the default).
	void set_sum_contrasts(const String &variable, bool sum);

	// Whether a variable is coded by sum contrasts in the models fitted from now on.
	bool sum_contrasts(const String &variable) const { return m_coding.sum_coded(variable); }

	// ── Order of the levels in plots ────────────────────────────────

	// The order in which the plots show the levels of categorical variables, by variable. It has no effect on the
	// models. Levels that are not in the list come after it, in the default order of the plot.
	using LevelOrders = std::map<String, Array<String>>;

	const LevelOrders &level_orders() const { return m_level_orders; }

	// Replace the orders of all the variables. A variable without levels has the default order.
	void set_level_orders(LevelOrders orders);

	// ── Append model values to the source DataTable ─────────────────

	// Request for append_columns_to_source(). Each column has a final header
	// name and an Array<double> of values whose length must equal
	// source->row_count(). NaN entries are stored as NaN in the target column
	// (displayed as an empty/"nan" cell in the source's view).
	struct AppendColumnsRequest
	{
		struct Column
		{
			String header;
			Array<double> values;
		};
		std::vector<Column> columns;
	};

	// Append one or more numeric columns to the source DataTable (Dataset or
	// Concordance). Only the source document's modified flag is flipped; the
	// Analysis itself is NOT marked modified (no Analysis state changes).
	// Throws if the source is unavailable, if a header already exists on the
	// source, if a values array length mismatches, or if the source is of an
	// unsupported concrete type.
	void append_columns_to_source(const AppendColumnsRequest &request);

	// Crash recovery (see Document): the fitted models are part of the content.
	void write_recovery_copy(const String &path) override;
	void restore_content(const String &path) override;

protected:

	void load() override;
	void write() override;
	bool content_modified() const override;

private:

	// Resolve the source path to a Handle<DataTable> via the project.
	void resolve_source();

	Handle<DataTable> m_source;
	String m_source_path;
	String m_file_version;
	std::vector<stats::Model> m_models;
	stats::FactorCoding m_coding; // reference levels and contrasts, shared by the models fitted in this analysis

	// The order of the levels in plots.
	LevelOrders m_level_orders;
	bool m_modified = false;
};


} // namespace phonometrica

#endif // PHONOMETRICA_ANALYSIS_HPP
