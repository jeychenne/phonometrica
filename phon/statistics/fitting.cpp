// Phonometrica — implementation of fitting.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Credits. The construction of the smooth terms of GAMs reimplements the conventions of mgcv's smoothCon (R package
// mgcv, version 1.9-3, by Simon N. Wood; Copyright (C) Simon N. Wood; GNU GPL version 2 or later): by-variables, the
// use of the penalty scaling, random-effect smooths and the labels of the terms; one rule is taken from its source,
// the constancy test of a numeric by-variable (sd > mean · eps · 1000). See the note before fit() and
// docs/about/adapted-code.rst. The checks of the response and of the design follow R's conventions (R Core Team):
// the integer test of R_nonint, the rank rule of lm.fit. Random-effects terms are coded as R's model.matrix codes
// them. The default priors of Bayesian fits (resolve_default_priors) are data-dependent weakly informative priors:
// the rule of Gelman et al. (2008), predictors rescaled and centred, also rstanarm's documented default for a
// Gaussian response (no rstanarm code is used), with PC priors on standard deviations (Simpson et al. 2017); they are
// not those of brms (see the comment there).
//
// References:
//   - Gelman, A., Jakulin, A., Pittau, M. G. & Su, Y.-S. (2008). A weakly informative default prior distribution for
//     logistic and other regression models. Annals of Applied Statistics 2(4), 1360-1383.
//   - Simpson, D., Rue, H., Riebler, A., Martins, T. G. & Sørbye, S. H. (2017). Penalising model component
//     complexity: a principled, practical approach to constructing priors. Statistical Science 32(1), 1-28.
//   - Wood, S. N. (2017). Generalized Additive Models: An Introduction with R (2nd ed.). Chapman and Hall/CRC.
//
// Note: The core architecture and integration logic were designed and authored by Julien Eychenne. The statistical
// estimation logic in this file was developed with the assistance of Claude Opus 4.6 and later (Anthropic), based on
// published statistical literature and reference R implementations. All AI-assisted logic has been manually audited,
// refactored, and validated against a diverse suite of datasets and reference R packages to ensure mathematical
// accuracy and implementation integrity. While every effort has been made to ensure reliability, this software is
// provided without a guarantee of being bug-free. In the event that discrepancies or errors are discovered, the author
// will do his best to address them.

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>
#include <map>
#include <set>
#include <cstdio>
#include <boost/math/distributions/normal.hpp>
#include <phon/statistics/fitting.hpp>
#include <phon/statistics/regression.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/smooth.hpp>
#include <phon/statistics/bayesian.hpp>
#include <phon/statistics/waic.hpp>
#include <phon/statistics/psis.hpp>

namespace phonometrica::stats {

// =====================================================================
// Internal types
// =====================================================================

namespace {

// A single column of the design matrix, with its coefficient name.
struct DesignColumn
{
	std::vector<double> values;
	String name;
	// The scale d of the column for the default priors of Bayesian fits
	// (resolve_default_priors): the standard deviation of a numeric
	// variable over the rows used, 1 for the columns of a factor, and for an
	// interaction the product of the scales of its components (so that the
	// prior of x:f does not depend on the origin of x). 1 if a standard
	// deviation is zero or not finite.
	double scale = 1.0;
	// Its components: the numeric variables (with their means over the rows
	// used) and the factor indicators (e.g. "f[b]") whose product it is. The
	// default priors are stated on the columns with the numeric components
	// centred (resolve_default_priors).
	std::vector<std::pair<std::string, double>> numeric_parts;
	std::vector<std::string> factor_parts;
};

// A variable expanded into its design columns.
// Continuous: one column. Categorical: one indicator column per level, the
// reference level first; a term uses all of them (indicator coding) or the
// k - 1 contrasts derived from them, as full_dummy_coding() decides.
struct ExpandedVariable
{
	String name;
	std::vector<DesignColumn> columns;
	bool numeric = true;
	bool sum_contrasts = false; // categorical only: sum contrasts instead of treatment contrasts
	Array<String> levels; // sorted levels for categorical variables (empty for numeric)
	double mean = 0;      // numeric only: mean over the rows used
};

// The columns a variable contributes to a term: the variable itself if it is
// numeric, its k indicator columns if `full`, its k - 1 contrasts otherwise:
// treatment contrasts are the indicators of the levels but the reference; sum
// contrasts are the same columns minus the indicator of the reference level.
static std::vector<DesignColumn> coded_columns(const ExpandedVariable &ev, bool full)
{
	if (ev.numeric || full) return ev.columns;
	std::vector<DesignColumn> cols(ev.columns.begin() + 1, ev.columns.end());
	if (ev.sum_contrasts)
	{
		const auto &ref = ev.columns[0].values;
		for (size_t k = 0; k < cols.size(); k++)
		{
			auto &dc = cols[k];
			dc.name = factor_column_name(ev.name, ev.levels[(intptr_t) k + 1], true);
			dc.factor_parts.assign(1, std::string(dc.name.data(), (size_t) dc.name.size()));
			for (size_t r = 0; r < ref.size(); r++) dc.values[r] -= ref[r];
		}
	}
	return cols;
}


// =====================================================================
// Column lookup
// =====================================================================

// Find the 0-based column index for a variable name in the DataTable.
// Returns -1 if not found.
static intptr_t find_column(const DataTable &data, const String &name)
{
	intptr_t nc = data.column_count();
	for (intptr_t j = 0; j < nc; j++)
	{
		if (data.get_header(j) == name) {
			return j;
		}
	}
	return -1;
}


// =====================================================================
// Type detection
// =====================================================================

// Read cell (row, col) as a finite double into *out. Returns false if the cell is missing or not numeric. Numbers are
// read with get_number(), at the precision the table stores them: a concordance's cells are rounded for display.
static bool try_get_number(const DataTable &data, intptr_t row, intptr_t col, double *out)
{
	double val = data.get_number(row, col);
	if (std::isfinite(val))
	{
		*out = val;
		return true;
	}
	return false;
}

// Whether a cell is one of the missing-value tokens. The list is the table's
// (DataTable::is_missing_value_token: empty, NA, nan, NaN, undefined and
// Praat's --undefined--), so that a column the table shows as numeric is
// numeric here too.
static bool is_missing_cell(const String &cell)
{
	return DataTable::is_missing_value_token(cell.view());
}

// Determine whether a column is numeric.
// A column is numeric if every non-missing cell parses as a finite double.
// Returns false (categorical) if any non-missing cell fails to parse. Cells
// that parse as a non-finite number (inf, 1e999) are refused earlier, in
// check_column_values().
static bool is_numeric_column(const DataTable &data, intptr_t col, const std::vector<intptr_t> &rows)
{
	for (intptr_t row : rows)
	{
		String cell = data.get_cell(row, col);
		if (is_missing_cell(cell)) continue;

		bool ok = false;
		double val = cell.to_float(&ok);
		if (!ok || !std::isfinite(val)) return false;
	}
	return true;
}


// =====================================================================
// Row selection (complete cases)
// =====================================================================

// Find all rows where every variable in the formula has a non-missing value.
static std::vector<intptr_t> find_complete_rows(const DataTable &data,
                                                  const std::vector<intptr_t> &col_indices)
{
	intptr_t nr = data.row_count();
	std::vector<intptr_t> rows;
	rows.reserve(nr);

	for (intptr_t i = 0; i < nr; i++)
	{
		bool complete = true;
		for (intptr_t col : col_indices)
		{
			if (is_missing_cell(data.get_cell(i, col)))
			{
				complete = false;
				break;
			}
		}
		if (complete) {
			rows.push_back(i);
		}
	}

	return rows;
}


// =====================================================================
// Checks on the values of a column
// =====================================================================

// What the non-missing cells of a column are, over the rows used.
struct ColumnValues
{
	intptr_t n_number = 0;      // finite numbers
	intptr_t n_text = 0;        // cells that are not numbers
	intptr_t n_comma = 0;       // text cells that are numbers written with a decimal comma
	std::map<std::string, intptr_t> nonfinite; // inf, -inf, 1e999, NAN...: count per token
	std::map<std::string, intptr_t> text;      // text cells: count per value

	intptr_t n_nonfinite() const
	{
		intptr_t k = 0;
		for (auto &kv : nonfinite) k += kv.second;
		return k;
	}
};

static ColumnValues column_values(const DataTable &data, intptr_t col, const std::vector<intptr_t> &rows)
{
	ColumnValues cv;
	for (intptr_t row : rows)
	{
		String cell = data.get_cell(row, col);
		if (is_missing_cell(cell)) continue;
		bool ok = false;
		double val = cell.to_float(&ok);
		std::string key(cell.data(), cell.size());
		if (ok && std::isfinite(val)) {
			cv.n_number++;
		}
		else if (ok) {
			cv.nonfinite[key]++;
		}
		else
		{
			cv.n_text++;
			cv.text[key]++;
			auto comma = key.find(',');
			if (comma != std::string::npos && key.find(',', comma + 1) == std::string::npos)
			{
				std::string dotted = key;
				dotted[comma] = '.';
				char *end = nullptr;
				double v = std::strtod(dotted.c_str(), &end);
				if (end == dotted.c_str() + dotted.size() && std::isfinite(v)) cv.n_comma++;
			}
		}
	}
	return cv;
}

// "'a' (3 rows), 'b' (1 row)": the most frequent values first, at most `max`.
static std::string list_values(const std::map<std::string, intptr_t> &counts, size_t max = 5)
{
	std::vector<std::pair<std::string, intptr_t>> v(counts.begin(), counts.end());
	std::stable_sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.second > b.second; });
	std::string out;
	for (size_t i = 0; i < v.size() && i < max; i++)
	{
		if (i > 0) out += ", ";
		out += "'" + v[i].first + "' (" + std::to_string(v[i].second) + (v[i].second == 1 ? " row)" : " rows)");
	}
	if (v.size() > max) out += ", ...";
	return out;
}

// Refuse the values of a column that would silently change the model:
//   - a non-finite number (inf, -inf, 1e999, NAN) in a column that is
//     otherwise numeric: it is neither a number a model can use nor a
//     missing value;
//   - a column that is categorical only because a few of its cells are not
//     numbers (at least 90% of its non-missing cells are numbers): most
//     likely a missing-value token the table does not know ("n/a", "-",
//     "null"), which would otherwise turn a covariate into a factor, or
//     numbers with a decimal comma. A reference level given for the column
//     says that it is meant to be categorical, and lifts this check.
// `what` names the role of the column ("predictor", "response", "offset"...).
static void check_column_values(const DataTable &data, intptr_t col, const std::vector<intptr_t> &rows,
                                const char *what, bool categorical_intended)
{
	auto cv = column_values(data, col, rows);
	String name = data.get_header(col);
	intptr_t n = cv.n_number + cv.n_text + cv.n_nonfinite();
	if (n == 0) return;

	if (cv.n_text == 0 && !cv.nonfinite.empty())
	{
		intptr_t k = cv.n_nonfinite();
		throw error("Column '%' (%) contains % in % of the rows used: a model needs finite numbers. Replace "
		            "these cells with NA if the values are missing, or with finite numbers",
		            name, what, String(("the non-finite value" + std::string(cv.nonfinite.size() > 1 ? "s " : " ")
		                                + list_values(cv.nonfinite)).c_str()), k);
	}
	if (cv.n_text == 0 || categorical_intended) return;

	if (cv.n_comma >= 0.9 * double(n))
	{
		throw error("Column '%' (%) looks like numbers written with a decimal comma (%): numbers must use a "
		            "decimal point (1.5, not 1,5). Convert the column, or set a reference level for it if it is "
		            "meant to be categorical",
		            name, what, String(list_values(cv.text, 3).c_str()));
	}
	intptr_t numbers = cv.n_number + cv.n_nonfinite();
	if (numbers >= 0.9 * double(n))
	{
		throw error("Column '%' (%) would be treated as categorical because % of its % non-missing cells are "
		            "not numbers: %. If these cells are missing values, replace them with NA or leave them "
		            "empty (the missing-value tokens are an empty cell, NA, nan, NaN, undefined and "
		            "--undefined--); if they are mistakes, correct them. If '%' is meant to be categorical, set a "
		            "reference level for it (option \"reference_levels\", or the menu of the analysis view) and "
		            "it will be used as a factor",
		            name, what, cv.n_text, n, String(list_values(cv.text).c_str()), name);
	}
}


// =====================================================================
// Data extraction
// =====================================================================

// Extract a numeric column for the given rows.
static std::vector<double> extract_numeric(const DataTable &data, intptr_t col,
                                            const std::vector<intptr_t> &rows)
{
	std::vector<double> values;
	values.reserve(rows.size());
	for (intptr_t row : rows)
	{
		double val = 0;
		try_get_number(data, row, col, &val);
		values.push_back(val);
	}
	return values;
}


// Collect sorted unique levels for a categorical column.
// If reference is non-empty and appears among the levels, it is placed first;
// all remaining levels follow in alphabetical order.
static Array<String> extract_levels(const DataTable &data, intptr_t col,
                                      const std::vector<intptr_t> &rows,
                                      const String &reference = String())
{
	// Use a map to collect unique levels in sorted order.
	std::map<std::string, bool> seen;
	for (intptr_t row : rows)
	{
		String cell = data.get_cell(row, col);
		std::string key(cell.data(), cell.size());
		seen[key] = true;
	}

	Array<String> levels;

	// Place the reference level first if specified and present.
	std::string ref_key;
	if (!reference.empty())
	{
		ref_key.assign(reference.data(), reference.size());
		if (seen.count(ref_key)) {
			levels.append(reference);
		}
	}

	for (auto &kv : seen)
	{
		if (!ref_key.empty() && kv.first == ref_key)
			continue; // already placed first
		levels.append(String(kv.first));
	}

	return levels;
}


// =====================================================================
// Variable expansion
// =====================================================================

// Expand a single variable into design columns: the column itself if it is
// numeric, one indicator column per level (reference first) if it is
// categorical. Which of them a term uses is decided by coded_columns().
static ExpandedVariable expand_variable(const DataTable &data, intptr_t col,
                                         const std::vector<intptr_t> &rows,
                                         const FactorCoding &coding)
{
	ExpandedVariable ev;
	String name = data.get_header(col);
	ev.name = name;

	if (is_numeric_column(data, col, rows))
	{
		// Continuous: one column, raw values.
		ev.numeric = true;
		DesignColumn dc;
		dc.name = name;
		dc.values = extract_numeric(data, col, rows);
		double sum = 0.0;
		for (double v : dc.values) sum += v;
		ev.mean = dc.values.empty() ? 0.0 : sum / double(dc.values.size());
		if (dc.values.size() >= 2)
		{
			double ss = 0.0;
			for (double v : dc.values) ss += (v - ev.mean) * (v - ev.mean);
			const double sd = std::sqrt(ss / double(dc.values.size() - 1));
			if (std::isfinite(sd) && sd > 0.0) dc.scale = sd;
		}
		dc.numeric_parts.emplace_back(std::string(name.data(), name.size()), ev.mean);
		ev.columns.push_back(std::move(dc));
	}
	else
	{
		ev.numeric = false;
		ev.sum_contrasts = coding.sum_coded(name);
		ev.levels = extract_levels(data, col, rows, coding.reference(name));

		if (ev.levels.size() < 2) {
			throw error("Categorical variable '%' has fewer than 2 levels", name);
		}

		for (intptr_t k = 0; k < ev.levels.size(); k++)
		{
			DesignColumn dc;
			dc.name = factor_column_name(name, ev.levels[k], false);
			dc.factor_parts.emplace_back(dc.name.data(), dc.name.size());
			dc.values.resize(rows.size(), 0.0);
			for (size_t r = 0; r < rows.size(); r++)
			{
				String cell = data.get_cell(rows[r], col);
				if (cell == ev.levels[k]) {
					dc.values[r] = 1.0;
				}
			}
			ev.columns.push_back(std::move(dc));
		}
	}

	return ev;
}


// =====================================================================
// Interaction expansion
// =====================================================================

// Build design columns for an interaction term (a:b or a:b:c): the products
// of the columns of its components, the last component varying fastest.
static std::vector<DesignColumn> build_interaction(const std::vector<std::vector<DesignColumn>> &components,
                                                    size_t n_rows)
{
	// Start with the columns from the first component.
	std::vector<DesignColumn> result = components[0];

	// Successively cross with each additional component.
	for (size_t c = 1; c < components.size(); c++)
	{
		auto &next = components[c];
		std::vector<DesignColumn> crossed;

		for (auto &left : result)
		{
			for (auto &right : next)
			{
				DesignColumn dc;
				dc.name = left.name;
				dc.name.append(":");
				dc.name.append(right.name);
				dc.scale = left.scale * right.scale;
				dc.numeric_parts = left.numeric_parts;
				dc.numeric_parts.insert(dc.numeric_parts.end(), right.numeric_parts.begin(), right.numeric_parts.end());
				dc.factor_parts = left.factor_parts;
				dc.factor_parts.insert(dc.factor_parts.end(), right.factor_parts.begin(), right.factor_parts.end());

				dc.values.resize(n_rows);
				for (size_t r = 0; r < n_rows; r++) {
					dc.values[r] = left.values[r] * right.values[r];
				}
				crossed.push_back(std::move(dc));
			}
		}

		result = std::move(crossed);
	}

	return result;
}

// The columns of a list of terms (the fixed part, or the left-hand side of a
// random term), with the coding of each factor given by R's margin rule.
// `expanded` maps each variable to its expansion.
template<class Lookup>
static std::vector<DesignColumn> build_term_columns(const Array<FixedTerm> &terms, bool intercept, Lookup expanded,
                                                    size_t n)
{
	auto coding = full_dummy_coding(terms, intercept,
	                                [&](const String &v) { return !expanded(v).numeric; });
	std::vector<DesignColumn> out;
	for (intptr_t i = 0; i < terms.size(); i++)
	{
		auto &ft = terms[i];
		std::vector<std::vector<DesignColumn>> components;
		for (intptr_t j = 0; j < ft.variables.size(); j++)
			components.push_back(coded_columns(expanded(ft.variables[j]), coding[(size_t) i][(size_t) j]));
		if (components.size() == 1)
		{
			for (auto &dc : components[0]) out.push_back(std::move(dc));
		}
		else
		{
			for (auto &dc : build_interaction(components, n)) out.push_back(std::move(dc));
		}
	}
	return out;
}


// =====================================================================
// Design matrix assembly
// =====================================================================

struct DesignMatrix
{
	Array<double> X;          // 2D design matrix (n × p)
	Array<double> y;          // response vector (n)
	Array<String> coef_names; // coefficient names (p)
	Array<String> response_levels; // for binary text response: [reference, success] (empty for numeric)
	Array<Model::VariableInfo> variable_info; // per-variable metadata for EMMs
	std::vector<double> col_scale; // DesignColumn::scale of each column (p)
	// DesignColumn::numeric_parts and factor_parts of each column (p)
	std::vector<std::vector<std::pair<std::string, double>>> col_numeric;
	std::vector<std::vector<std::string>> col_factor;
	intptr_t nobs = 0;
	intptr_t ncol = 0;
};


static DesignMatrix build_design_matrix(const DataTable &data, const Formula &formula,
                                         const std::vector<intptr_t> &rows,
                                         const String &family,
                                         const FactorCoding &coding)
{
	size_t n = rows.size();

	// ── Expand all unique variables ──────────────────────────────────

	// Collect unique variable names from fixed terms (excluding response).
	std::map<std::string, intptr_t> var_col_map;  // variable name → column index in DataTable
	std::map<std::string, ExpandedVariable> var_exp_map; // variable name → expanded columns

	auto ensure_expanded = [&](const String &name)
	{
		std::string key(name.data(), name.size());
		if (var_col_map.find(key) != var_col_map.end()) return;

		intptr_t col = find_column(data, name);
		if (col < 0) {
			throw error("Variable '%' not found in data", name);
		}
		var_col_map[key] = col;
		var_exp_map[key] = expand_variable(data, col, rows, coding);
	};

	for (intptr_t i = 0; i < formula.fixed.size(); i++)
	{
		auto &ft = formula.fixed[i];
		for (intptr_t j = 0; j < ft.variables.size(); j++) {
			ensure_expanded(ft.variables[j]);
		}
	}

	// ── Build columns for each fixed term ────────────────────────────

	std::vector<DesignColumn> all_columns;

	// Intercept
	if (formula.intercept)
	{
		DesignColumn dc;
		dc.name = "Intercept";
		dc.values.assign(n, 1.0);
		all_columns.push_back(std::move(dc));
	}

	// Fixed-effects terms, each factor coded as R's model.matrix codes it.
	auto lookup = [&](const String &name) -> const ExpandedVariable & {
		return var_exp_map[std::string(name.data(), name.size())];
	};
	for (auto &dc : build_term_columns(formula.fixed, formula.intercept, lookup, n)) {
		all_columns.push_back(std::move(dc));
	}

	// ── Response variable ────────────────────────────────────────────

	intptr_t resp_col = find_column(data, formula.response);
	if (resp_col < 0) {
		throw error("Response variable '%' not found in data", formula.response);
	}

	bool resp_is_numeric = is_numeric_column(data, resp_col, rows);
	Array<String> resp_levels;   // populated only for binary text response

	if (!resp_is_numeric)
	{
		// Non-numeric response: allowed only for binomial, and must have exactly 2 levels.
		if (family != "binomial") {
			throw error("Response variable '%' must be numeric for family '%'",
			            formula.response, family);
		}
		// For the response, also honour user-specified reference level.
		resp_levels = extract_levels(data, resp_col, rows,
		                              coding.reference(formula.response));
		if (resp_levels.size() != 2)
		{
			throw error("Binomial response '%' must have exactly 2 levels (found %)",
			            formula.response, resp_levels.size());
		}
		// First level = 0 (reference), second = 1 (success).
	}

	// ── Assemble into Array<double> ──────────────────────────────────

	intptr_t p = (intptr_t)all_columns.size();

	DesignMatrix dm;
	dm.nobs = (intptr_t)n;
	dm.ncol = p;
	dm.response_levels = std::move(resp_levels);

	// X: n × p matrix
	dm.X = Array<double>((intptr_t)n, p, 0.0);
	for (intptr_t j = 0; j < p; j++)
	{
		for (intptr_t i = 0; i < (intptr_t)n; i++) {
			dm.X(i, j) = all_columns[j].values[i];
		}
	}

	// y: response vector
	dm.y = Array<double>((intptr_t)n, 0.0);

	if (!resp_is_numeric)
	{
		// Binary text response: code as 0/1 using the sorted levels.
		// First level = 0, second = 1.
		for (size_t i = 0; i < n; i++)
		{
			String cell = data.get_cell(rows[i], resp_col);
			dm.y[(intptr_t) i] = (cell == dm.response_levels[1]) ? 1.0 : 0.0;
		}
	}
	else
	{
		auto resp_vals = extract_numeric(data, resp_col, rows);
		for (intptr_t i = 0; i < (intptr_t)n; i++) {
			dm.y[i] = resp_vals[i];
		}
	}

	// Coefficient names
	for (intptr_t j = 0; j < p; j++) {
		dm.coef_names.append(all_columns[j].name);
		dm.col_scale.push_back(all_columns[j].scale);
		dm.col_numeric.push_back(all_columns[j].numeric_parts);
		dm.col_factor.push_back(all_columns[j].factor_parts);
	}

	// Variable metadata for post-hoc analysis (estimated marginal means).
	// One entry per unique predictor variable, recording whether it is
	// numeric or categorical and (for categoricals) the full level set.
	for (auto &kv : var_exp_map)
	{
		Model::VariableInfo vi;
		vi.name = String(kv.first);
		vi.numeric = kv.second.numeric;
		vi.levels = kv.second.levels;
		vi.sum_contrasts = kv.second.sum_contrasts;
		vi.mean = kv.second.numeric ? kv.second.mean : std::numeric_limits<double>::quiet_NaN();
		dm.variable_info.append(std::move(vi));
	}

	return dm;
}


// =====================================================================
// Rank of a design matrix
// =====================================================================

// Columns that are linear combinations of other columns.
struct RankResult
{
	intptr_t rank = 0;
	// Aliased columns: each is a combination of columns that come before it
	// (the coefficients R reports as NA), in column order.
	std::vector<intptr_t> aliased;
	// For each aliased column, the combination: (earlier column, coefficient)
	// in the units of X. Empty for a column that is zero in every row.
	std::vector<std::vector<std::pair<intptr_t, double>>> combination;
};

// R's tolerance for lm.fit and glm.fit (dqrdc2): a column whose norm, once
// the columns before it are projected out, is below 1e-7 times its own norm
// is aliased.
static constexpr double rank_tolerance = 1e-7;

// The rank of X, tested on its columns scaled to unit length (so that the
// test measures collinearity, not units), with R's rule: the columns are
// taken in order and a column is aliased when it is (to the tolerance) a
// combination of the columns kept before it. A Householder QR without
// pivoting settles the usual full-rank case; the aliased columns of a
// deficient matrix are then found one at a time (Gram-Schmidt with
// reorthogonalization), which also gives their combinations.
static RankResult design_rank(const Eigen::Ref<const Eigen::MatrixXd> &X)
{
	const intptr_t n = X.rows(), p = X.cols();
	RankResult res;
	if (p == 0) return res;

	Eigen::VectorXd norms(p);
	bool any_zero = false;
	for (intptr_t j = 0; j < p; j++)
	{
		norms[j] = X.col(j).norm();
		if (!(norms[j] > 0) || !std::isfinite(norms[j])) any_zero = true;
	}

	if (!any_zero && n >= p)
	{
		Eigen::MatrixXd A = X * norms.cwiseInverse().asDiagonal();
		Eigen::HouseholderQR<Eigen::MatrixXd> qr(A);
		const auto &R = qr.matrixQR();
		bool full = true;
		for (intptr_t j = 0; j < p && full; j++)
			full = std::abs(R(j, j)) >= rank_tolerance;
		if (full)
		{
			res.rank = p;
			return res;
		}
	}

	const intptr_t qmax = std::min(n, p);
	Eigen::MatrixXd Q(n, qmax);
	Eigen::MatrixXd Rk = Eigen::MatrixXd::Zero(qmax, qmax);
	std::vector<intptr_t> kept;
	for (intptr_t j = 0; j < p; j++)
	{
		if (!(norms[j] > 0) || !std::isfinite(norms[j]))
		{
			res.aliased.push_back(j);
			res.combination.emplace_back();
			continue;
		}
		const intptr_t r = (intptr_t) kept.size();
		Eigen::VectorXd v = X.col(j) / norms[j];
		Eigen::VectorXd c = Eigen::VectorXd::Zero(r);
		for (int pass = 0; pass < 2 && r > 0; pass++)
		{
			Eigen::VectorXd d = Q.leftCols(r).transpose() * v;
			v -= Q.leftCols(r) * d;
			c += d;
		}
		double rn = v.norm();
		if (rn < rank_tolerance || r >= qmax)
		{
			Eigen::VectorXd b = Rk.topLeftCorner(r, r).triangularView<Eigen::Upper>().solve(c);
			std::vector<std::pair<intptr_t, double>> comb;
			for (intptr_t i = 0; i < r; i++)
				comb.emplace_back(kept[(size_t) i], b[i] * norms[j] / norms[kept[(size_t) i]]);
			res.aliased.push_back(j);
			res.combination.push_back(std::move(comb));
		}
		else
		{
			Q.col(r) = v / rn;
			Rk.block(0, r, r, 1) = c;
			Rk(r, r) = rn;
			kept.push_back(j);
		}
	}
	res.rank = (intptr_t) kept.size();
	return res;
}

static std::string str_of(const String &s)
{
	return std::string(s.data(), (size_t) s.size());
}

static std::string format_number(double v)
{
	char buf[32];
	std::snprintf(buf, sizeof buf, "%.4g", v);
	return buf;
}

// "lin = 3*Intercept + 2*x1", or "zero is 0 in every row used".
static std::string describe_alias(const RankResult &rr, size_t k, const std::vector<std::string> &names)
{
	const std::string &name = names[(size_t) rr.aliased[k]];
	const auto &comb = rr.combination[k];
	double big = 0;
	for (auto &t : comb) big = std::max(big, std::abs(t.second));
	std::string out = "'" + name + "'";
	if (comb.empty() || big == 0) return out + " is 0 in every row used";
	out += " = ";
	int shown = 0, total = 0;
	for (auto &t : comb)
	{
		if (std::abs(t.second) <= 1e-8 * big) continue;
		total++;
		if (shown == 6) continue;
		double c = t.second;
		bool neg = c < 0;
		if (shown > 0) out += neg ? " - " : " + ";
		else if (neg) out += "-";
		double a = std::abs(c);
		std::string num = format_number(a);
		if (num != "1") out += num + "*";
		out += names[(size_t) t.first];
		shown++;
	}
	if (total > shown) out += " + ... (" + std::to_string(total - shown) + " more)";
	return out;
}

static std::string format_lines(const RankResult &rr, const std::vector<std::string> &names)
{
	std::string out;
	size_t max = 8;
	for (size_t k = 0; k < rr.aliased.size() && k < max; k++)
		out += "\n  - " + describe_alias(rr, k, names);
	if (rr.aliased.size() > max)
		out += "\n  - ... and " + std::to_string(rr.aliased.size() - max) + " more";
	return out;
}


// The fixed-effects design must have full column rank: a rank-deficient
// design stops the fit with an error that names the aliased columns, how
// each is a combination of the others, the likely cause, and (for a formula
// that is not hierarchical) versions of the model that can be estimated. No
// column is dropped. Checked before any engine runs, for every family and
// for the fixed part of mixed models and GAMs.
static void check_fixed_rank(const DesignMatrix &dm, const DataTable &data, const Formula &formula,
                             const std::vector<intptr_t> &rows, const String &family,
                             const FactorCoding &coding)
{
	const intptr_t n = dm.nobs, p = dm.ncol;
	if (p == 0) return;
	Eigen::Map<const Eigen::MatrixXd> X(dm.X.data(), n, p);
	auto rr = design_rank(X);
	if (rr.rank == p) return;

	std::vector<std::string> names;
	for (intptr_t j = 0; j < p; j++) names.push_back(str_of(dm.coef_names[j]));

	auto info = [&](const String &v) -> const Model::VariableInfo * {
		for (intptr_t i = 0; i < dm.variable_info.size(); i++)
			if (dm.variable_info[i].name == v) return &dm.variable_info[i];
		return nullptr;
	};
	auto is_factor = [&](const String &v) {
		auto *vi = info(v);
		return vi && !vi->numeric;
	};
	auto cell_of = [&](intptr_t row, const String &v) {
		return data.get_cell(row, find_column(data, v));
	};

	std::vector<std::string> causes;

	// Empty cells of the interactions of factors.
	for (intptr_t t = 0; t < formula.fixed.size(); t++)
	{
		Array<String> factors;
		for (intptr_t v = 0; v < formula.fixed[t].variables.size(); v++)
			if (is_factor(formula.fixed[t].variables[v])) factors.append(formula.fixed[t].variables[v]);
		if (factors.size() < 2) continue;
		double ncells = 1;
		for (intptr_t f = 0; f < factors.size(); f++) ncells *= (double) info(factors[f])->levels.size();
		if (ncells > 1e5) continue;
		std::set<std::vector<std::string>> seen;
		for (intptr_t r : rows)
		{
			std::vector<std::string> key;
			for (intptr_t f = 0; f < factors.size(); f++) key.push_back(str_of(cell_of(r, factors[f])));
			seen.insert(std::move(key));
		}
		if ((double) seen.size() >= ncells) continue;
		// List the first empty cells, in level order.
		std::vector<std::string> empty;
		std::vector<intptr_t> idx((size_t) factors.size(), 0);
		intptr_t nempty = (intptr_t) ncells - (intptr_t) seen.size();
		while (true)
		{
			std::vector<std::string> key;
			for (intptr_t f = 0; f < factors.size(); f++) key.push_back(str_of(info(factors[f])->levels[idx[(size_t) f]]));
			if (!seen.count(key) && empty.size() < 3)
			{
				std::string c;
				for (intptr_t f = 0; f < factors.size(); f++)
					c += std::string(f ? ", " : "") + str_of(factors[f]) + " = " + key[(size_t) f];
				empty.push_back(c);
			}
			intptr_t f = factors.size() - 1;
			while (f >= 0 && ++idx[(size_t) f] == info(factors[f])->levels.size()) idx[(size_t) f--] = 0;
			if (f < 0) break;
		}
		std::string label;
		for (intptr_t f = 0; f < factors.size(); f++) label += std::string(f ? " x " : "") + str_of(factors[f]);
		std::string c = std::to_string(nempty) + (nempty == 1 ? " cell" : " cells") + " of " + label +
		                (nempty == 1 ? " has" : " have") + " no observation (";
		for (size_t e = 0; e < empty.size(); e++) c += (e ? "; " : "") + empty[e];
		if ((intptr_t) empty.size() < nempty) c += "; ...";
		causes.push_back(c + "), so the interaction cannot be estimated for " + (nempty == 1 ? "it" : "them") +
		                 ": merge or drop levels, or leave the interaction out");
	}

	// A factor nested in another: each level of g occurs with one level of a.
	Array<String> fvars;
	for (intptr_t t = 0; t < formula.fixed.size(); t++)
		for (intptr_t v = 0; v < formula.fixed[t].variables.size(); v++)
		{
			const String &x = formula.fixed[t].variables[v];
			bool dup = false;
			for (intptr_t k = 0; k < fvars.size(); k++) dup = dup || fvars[k] == x;
			if (!dup) fvars.append(x);
		}
	for (intptr_t i = 0; i < fvars.size(); i++)
	{
		for (intptr_t j = 0; j < fvars.size(); j++)
		{
			if (i == j || !is_factor(fvars[i]) || !is_factor(fvars[j])) continue;
			const String &g = fvars[i], &a = fvars[j];
			std::map<std::string, std::string> parent;
			bool nested = true;
			for (intptr_t r : rows)
			{
				auto kg = str_of(cell_of(r, g)), ka = str_of(cell_of(r, a));
				auto it = parent.find(kg);
				if (it == parent.end()) parent[kg] = ka;
				else if (it->second != ka) { nested = false; break; }
			}
			if (!nested) continue;
			if (info(g)->levels.size() == info(a)->levels.size())
			{
				if (i < j)
					causes.push_back("'" + str_of(g) + "' and '" + str_of(a) + "' are the same classification of the "
					                 "rows under two names: keep one of them");
			}
			else
				causes.push_back("each level of '" + str_of(g) + "' occurs with a single level of '" + str_of(a) +
				                 "' ('" + str_of(g) + "' is nested in '" + str_of(a) + "'), so the effect of '" +
				                 str_of(a) + "' is part of that of '" + str_of(g) + "': if '" + str_of(g) +
				                 "' is a grouping variable such as speaker or word, use it as a random effect, (1 | " +
				                 str_of(g) + ")");
		}
	}

	// A covariate that does not vary.
	for (intptr_t i = 0; i < fvars.size(); i++)
	{
		auto *vi = info(fvars[i]);
		if (!vi || !vi->numeric) continue;
		intptr_t col = find_column(data, fvars[i]);
		double first = 0;
		bool constant = true, have = false;
		for (intptr_t r : rows)
		{
			double v = data.get_number(r, col);
			if (!have) { first = v; have = true; }
			else if (v != first) { constant = false; break; }
		}
		if (have && constant)
			causes.push_back("'" + str_of(fvars[i]) + "' has the same value (" + format_number(first) +
			                 ") in every row used, so it carries no information" +
			                 (formula.intercept ? " beyond the intercept" : ""));
	}

	// Two columns that are copies or multiples of each other.
	for (size_t k = 0; k < rr.aliased.size(); k++)
	{
		auto &comb = rr.combination[k];
		int nz = 0;
		intptr_t other = -1;
		double big = 0;
		for (auto &t : comb) big = std::max(big, std::abs(t.second));
		for (auto &t : comb)
			if (std::abs(t.second) > 1e-8 * big) { nz++; other = t.first; }
		if (nz == 1 && names[(size_t) other] != "Intercept")
			causes.push_back("'" + names[(size_t) rr.aliased[k]] + "' and '" + names[(size_t) other] +
			                 "' carry the same information (one is a multiple of the other): keep one of them");
	}

	// A formula that is not hierarchical, and estimable versions of it.
	auto closure = hierarchical_closure(formula.fixed);
	std::vector<std::string> versions;
	if (closure.size() != formula.fixed.size())
	{
		std::string missing;
		for (intptr_t i = 0; i < closure.size(); i++)
		{
			bool present = false;
			for (intptr_t j = 0; j < formula.fixed.size(); j++) present = present || formula.fixed[j] == closure[i];
			if (!present) missing += (missing.empty() ? "" : ", ") + str_of(closure[i].to_string());
		}
		causes.push_back("the formula is not hierarchical (it lacks the lower-order terms " + missing +
		                 "), so the columns of an interaction, which then have one indicator per cell, overlap "
		                 "with the other terms" + std::string(formula.intercept ? " or with the intercept" : ""));

		auto estimable = [&](const Formula &alt) {
			try
			{
				auto adm = build_design_matrix(data, alt, rows, family, coding);
				if (adm.nobs <= adm.ncol) return false;
				Eigen::Map<const Eigen::MatrixXd> AX(adm.X.data(), adm.nobs, adm.ncol);
				return design_rank(AX).rank == adm.ncol;
			}
			catch (...)
			{
				return false;
			}
		};
		if (formula.intercept)
		{
			Formula alt = formula;
			alt.intercept = false;
			if (estimable(alt)) versions.push_back(str_of(alt.to_string()));
		}
		Formula alt = formula;
		alt.fixed = closure;
		if (estimable(alt)) versions.push_back(str_of(alt.to_string()));
	}

	std::string msg = "The fixed effects cannot all be estimated: the design matrix has " + std::to_string(p) +
	                  " columns but rank " + std::to_string(rr.rank) + ", so " + std::to_string(p - rr.rank) +
	                  (p - rr.rank == 1 ? " coefficient is" : " coefficients are") +
	                  " not determined by the data (R would report " + (p - rr.rank == 1 ? "it" : "them") +
	                  " as NA). These columns are combinations of the others:" + format_lines(rr, names);
	if (causes.empty())
		msg += "\nLikely cause: two or more predictors carry the same information (one is a sum or a multiple "
		       "of others): remove the redundant one.";
	else
	{
		msg += causes.size() == 1 ? "\nLikely cause: " : "\nLikely causes:";
		if (causes.size() == 1) msg += causes[0] + ".";
		else
			for (auto &c : causes) msg += "\n  - " + c + ".";
	}
	if (!versions.empty())
	{
		msg += "\nThe model can be estimated if it is written ";
		for (size_t i = 0; i < versions.size(); i++)
			msg += std::string(i ? " or " : "") + versions[i];
		msg += ".";
	}
	throw error(msg);
}


// =====================================================================
// Grouping factor construction
// =====================================================================

// The mean of a covariate over the rows used (the value of a smooth's
// covariate in the reference grid of marginal means, audit A7-F7).
static double vector_mean(const std::vector<double> &x)
{
	if (x.empty()) return std::numeric_limits<double>::quiet_NaN();
	double sum = 0.0;
	for (double v : x) sum += v;
	return sum / double(x.size());
}


// Build a GroupingInfo from a RandomTerm and the DataTable.
// Expands slope variables into design columns with the coding of the fixed effects.
// The Z_design matrix is n_obs × nterms, row-major.
//
// For a synthetic group (rt.is_synthetic_group, e.g. rt.group == "school:classroom"),
// the grouping factor is built from the cartesian-product key of the named
// columns over the observed rows. The display name and level strings use
// ':' as a join character; internally we use a NUL byte for keying so that
// literal colons in cell values cannot collide with the separator.
static GroupingInfo build_grouping(const DataTable &data, const RandomTerm &rt,
                                    const std::vector<intptr_t> &rows,
                                    const FactorCoding &coding)
{
	GroupingInfo gi;

	// ── Grouping factor ──────────────────────────────────────────────

	if (rt.is_synthetic_group)
	{
		// Split rt.group on ':' and resolve each component column.
		std::vector<intptr_t> gcols;
		std::vector<String> comp_names;
		intptr_t start = 0;
		intptr_t n = rt.group.size();
		const char *gdata = rt.group.data();
		for (intptr_t i = 0; i <= n; i++)
		{
			if (i == n || gdata[i] == ':')
			{
				String comp(gdata + start, i - start);
				intptr_t c = find_column(data, comp);
				if (c < 0) {
					throw error("Grouping variable '%' not found in data", comp);
				}
				gcols.push_back(c);
				comp_names.push_back(comp);
				start = i + 1;
			}
		}

		gi.name = rt.group;  // keep colon-joined display name

		// Build per-row keys (NUL-separated) and collect uniques in sorted order.
		std::vector<std::string> row_keys;
		row_keys.reserve(rows.size());
		std::map<std::string, bool> seen;
		for (intptr_t row : rows)
		{
			std::string key;
			for (size_t k = 0; k < gcols.size(); k++)
			{
				if (k > 0) key.push_back('\0');
				String cell = data.get_cell(row, gcols[k]);
				key.append(cell.data(), cell.size());
			}
			row_keys.push_back(key);
			seen[key] = true;
		}

		// Levels: emit in sorted-key order.
		Array<String> levels;
		std::map<std::string, intptr_t> level_map;
		intptr_t idx = 0;
		for (auto &kv : seen)
		{
			// Reconstruct the name of the level from the NUL-separated key.
			std::vector<String> values;
			for (size_t from = 0; ; )
			{
				size_t to = kv.first.find('\0', from);
				values.push_back(String(kv.first.substr(from, to == std::string::npos ? to : to - from)));
				if (to == std::string::npos) break;
				from = to + 1;
			}
			levels.append(nested_level_name(values));
			level_map[kv.first] = idx++;
		}
		gi.levels = std::move(levels);
		gi.nlevels = gi.levels.size();

		if (gi.nlevels < 2) {
			throw error("Synthetic grouping factor '%' must have at least 2 levels (got % unique combination%)",
			            gi.name, (long) gi.nlevels, gi.nlevels == 1 ? "" : "s");
		}

		gi.indices.reserve(rows.size());
		for (auto &k : row_keys) {
			gi.indices.push_back(level_map[k]);
		}
	}
	else
	{
		intptr_t gcol = find_column(data, rt.group);
		if (gcol < 0) {
			throw error("Grouping variable '%' not found in data", rt.group);
		}

		gi.name = data.get_header(gcol);
		gi.levels = extract_levels(data, gcol, rows);
		gi.nlevels = gi.levels.size();

		if (gi.nlevels < 2) {
			throw error("Grouping factor '%' must have at least 2 levels", gi.name);
		}

		// Build a fast lookup: level string → 0-based index.
		std::map<std::string, intptr_t> level_map;
		for (intptr_t k = 0; k < gi.levels.size(); k++) {
			std::string key(gi.levels[k].data(), gi.levels[k].size());
			level_map[key] = k;
		}

		gi.indices.reserve(rows.size());
		for (intptr_t row : rows)
		{
			String cell = data.get_cell(row, gcol);
			std::string key(cell.data(), cell.size());
			gi.indices.push_back(level_map[key]);
		}
	}

	// ── Z design matrix ──────────────────────────────────────────────
	//
	// Collect design columns: intercept first (if present), then the slope
	// terms. Factors are coded as in the fixed part, by R's margin rule
	// applied to the left-hand side of the bar with its own intercept (as
	// lme4 does with model.matrix): (1 + a | g) has k - 1 contrasts for a,
	// (0 + a | g) one column per level.

	size_t n = rows.size();
	std::vector<std::vector<double>> z_columns;

	if (rt.intercept)
	{
		gi.term_names.append("Intercept");
		gi.term_scales.push_back(1.0);
		gi.term_numeric.emplace_back();
		gi.term_factor.emplace_back();
		z_columns.push_back(std::vector<double>(n, 1.0));
	}

	std::map<std::string, ExpandedVariable> slope_vars;
	for (intptr_t s = 0; s < rt.slopes.size(); s++)
	{
		for (intptr_t v = 0; v < rt.slopes[s].variables.size(); v++)
		{
			const String &name = rt.slopes[s].variables[v];
			std::string key(name.data(), name.size());
			if (slope_vars.count(key)) continue;
			intptr_t scol = find_column(data, name);
			if (scol < 0) {
				throw error("Slope variable '%' not found in data", name);
			}
			slope_vars[key] = expand_variable(data, scol, rows, coding);
		}
	}
	auto lookup = [&](const String &name) -> const ExpandedVariable & {
		return slope_vars[std::string(name.data(), name.size())];
	};
	for (auto &dc : build_term_columns(rt.slopes, rt.intercept, lookup, n))
	{
		gi.term_names.append(dc.name);
		gi.term_scales.push_back(dc.scale);
		gi.term_numeric.push_back(dc.numeric_parts);
		gi.term_factor.push_back(dc.factor_parts);
		z_columns.push_back(std::move(dc.values));
	}

	gi.nterms = (intptr_t)z_columns.size();

	if (gi.nterms == 0) {
		throw error("Random-effects term for '%' has no terms (no intercept and no slopes)", rt.group);
	}

	// The columns of one random term must be linearly independent, or its
	// covariance matrix is not identified.
	{
		Eigen::MatrixXd Zt((Eigen::Index) n, (Eigen::Index) gi.nterms);
		for (intptr_t t = 0; t < gi.nterms; t++)
			for (size_t i = 0; i < n; i++) Zt((Eigen::Index) i, t) = z_columns[(size_t) t][i];
		auto rr = design_rank(Zt);
		if (rr.rank < gi.nterms)
		{
			std::vector<std::string> names;
			for (intptr_t t = 0; t < gi.term_names.size(); t++) names.push_back(str_of(gi.term_names[t]));
			std::string msg = "In the random-effects term " + str_of(rt.to_string()) + ", the " +
			                  std::to_string(gi.nterms) + " columns have rank " + std::to_string(rr.rank) +
			                  ": some of them are combinations of the others, so their variances cannot be "
			                  "estimated:" + format_lines(rr, names) +
			                  "\nWrite the term so that every column carries information of its own: for an "
			                  "interaction without its lower-order terms, remove the intercept (0 + a:b | g) or add "
			                  "the lower-order terms (1 + a*b | g); otherwise remove the redundant variable.";
			throw error(msg);
		}
	}

	// (Random terms with many variance and correlation parameters are reported
	// by Bayesian fits only, bayesian_range_warning and bayesian_cost_notice
	// below: fix batch 30. A frequentist fit says nothing about their number,
	// as lme4 does not; a term the data do not support gives the singular-fit
	// warning.)

	// Pack into row-major Z_design: n × nterms
	gi.Z_design.resize(n * gi.nterms);
	for (size_t i = 0; i < n; i++)
	{
		for (intptr_t t = 0; t < gi.nterms; t++) {
			gi.Z_design[i * gi.nterms + t] = z_columns[t][i];
		}
	}

	return gi;
}


} // anonymous namespace


// =====================================================================
// Public reconstruction helper
// =====================================================================

String nested_level_name(const std::vector<String> &values)
{
	std::string name;
	for (size_t k = 0; k < values.size(); k++)
	{
		if (k > 0) name.push_back(':');
		const std::string v(values[k].data(), (size_t) values[k].size());
		if (values.size() == 1 || (v.find(':') == std::string::npos && (v.empty() || v[0] != '"')))
		{
			name += v;
			continue;
		}
		name.push_back('"');
		for (char c : v)
		{
			if (c == '"') name.push_back('"');
			name.push_back(c);
		}
		name.push_back('"');
	}
	return String(name);
}


std::vector<String> split_nested_level(const String &name, size_t n)
{
	if (n == 1) return {name};
	const std::string s(name.data(), (size_t) name.size());
	std::vector<String> values;
	for (size_t i = 0; ; i++)   // i: start of a value
	{
		std::string v;
		if (i < s.size() && s[i] == '"')
		{
			bool closed = false;
			for (i++; i < s.size() && !closed; i++)
			{
				if (s[i] != '"') v.push_back(s[i]);
				else if (i + 1 < s.size() && s[i + 1] == '"') { v.push_back('"'); i++; }
				else closed = true;
			}
			if (!closed || (i < s.size() && s[i] != ':')) { values.clear(); break; }
		}
		else
		{
			while (i < s.size() && s[i] != ':') v.push_back(s[i++]);
		}
		values.push_back(String(v));
		if (i >= s.size()) break;
	}
	if (values.size() == n) return values;

	// Values joined without quotes: they are known if there are n of them.
	values.clear();
	size_t from = 0;
	for (size_t i = 0; i <= s.size(); i++)
		if (i == s.size() || s[i] == ':')
		{
			values.push_back(String(s.substr(from, i - from)));
			from = i + 1;
		}
	if (values.size() != n) values.clear();
	return values;
}


GroupingInfo build_re_design_info(const DataTable &data, const RandomTerm &rt,
                                   const std::vector<intptr_t> &rows,
                                   const FactorCoding &coding)
{
	return build_grouping(data, rt, rows, coding);
}


FactorCoding fitted_coding(const Model &model, FactorCoding fallback)
{
	for (auto *infos : {&model.random_variable_info, &model.variable_info})
	{
		for (intptr_t i = 0; i < infos->size(); i++)
		{
			auto &vi = (*infos)[i];
			if (vi.numeric || vi.levels.empty()) continue;
			fallback.reference_levels[vi.name] = vi.levels[0];
			fallback.sum_contrasts[vi.name] = vi.sum_contrasts;
		}
	}
	return fallback;
}


// =====================================================================
// AR(1) coefficient by profile REML
// =====================================================================
//
// mgcv takes ρ from the user. As an option, Phonometrica picks the ρ that
// minimises the REML score of the Gaussian GAM, which includes the
// log-determinant of the AR(1) transform: the restricted likelihood is then
// profiled over ρ, with λ re-selected at each ρ. The score is REML (a GCV
// score is not comparable across ρ), or ML for a model fitted by ML, whose
// likelihood is then maximised over ρ as well; the final model is refitted at
// ρ̂ with the requested criterion. Search: a grid over [−0.9, 0.95], then
// golden-section refinement around the best grid point. This estimate is
// Phonometrica's own (it is not taken from mgcv or itsadug); the REML score
// it minimises is mgcv's, with bam()'s AR(1) correction (see penalized_lm()).
static double profile_ar_rho(const Array<double> &y, const Array<double> &X,
                             intptr_t n_parametric, const std::vector<SmoothColumnRange> &ranges,
                             const Array<double> &off, const std::vector<intptr_t> &ar_starts,
                             FittingCallback progress, Method method)
{
	const Method crit = method == Method::ML ? Method::ML : Method::REML;
	constexpr double rho_min = -0.99, rho_max = 0.99;
	int step = 0;
	const int total = 45;
	auto score = [&](double r) {
		double v = penalized_lm(y, X, n_parametric, ranges, nullptr, off, crit, r, ar_starts).smoothing_score;
		if (progress) progress(std::min(++step, total), total);
		return std::isfinite(v) ? v : 1e300;
	};

	double best_r = 0, best = std::numeric_limits<double>::max();
	std::vector<double> grid;
	for (int g = -9; g <= 9; g++) grid.push_back(0.1 * g);
	grid.push_back(0.95);
	for (double r : grid)
	{
		double v = score(r);
		if (v < best) { best = v; best_r = r; }
	}

	double a = std::max(rho_min, best_r - 0.1), b = std::min(rho_max, best_r + 0.1);
	const double gr = 0.5 * (std::sqrt(5.0) - 1.0);
	double c = b - gr * (b - a), d = a + gr * (b - a);
	double fc = score(c), fd = score(d);
	while (b - a > 1e-5)
	{
		if (fc < fd) { b = d; d = c; fd = fc; c = b - gr * (b - a); fc = score(c); }
		else         { a = c; c = d; fc = fd; d = a + gr * (b - a); fd = score(d); }
	}
	double r_hat = 0.5 * (a + b);
	if (std::min(fc, fd) > best) r_hat = best_r;
	return r_hat;
}


// =====================================================================
// Public fit() entry point
// =====================================================================

// Generalized additive models. The construction of the smooth terms in fit_impl reimplements parts of the R package
// mgcv, version 1.9-3 (Copyright (C) Simon N. Wood; GNU GPL version 2 or later;
// https://CRAN.R-project.org/package=mgcv), with its publications, documentation and source code as the reference:
// by-variables as smoothCon builds them (one centred block per level of a factor; no block for the first level of an
// ordered factor, which difference smooths reproduce; an uncentred block for a numeric variable, with smoothCon's
// constancy test, sd > mean·ε·1000, taken from its source), the use of the penalty scaling (scale.penalty),
// random-effect smooths, and the labels of the terms. Difference smooths and the profile of the AR(1) ρ are
// Phonometrica's own. See docs/about/adapted-code.rst.

// ── Difference smooths ───────────────────────────────────────────────
//
// The rule that makes a by-factor smooth a set of difference smooths
// (provisional decision of the main session for the author, 2026-12-13,
// widened the same day after reading Wieling 2018 and Sóskuthy 2021). Among
// the smooths of the same variable(s) with the same basis that have no `by`
// or a factor `by` (a numeric `by` is a term of its own and does not take
// part), one is complete and every other by-factor smooth is a set of
// difference smooths, built for every level of its factor except the
// reference level of that factor (the level that the parametric coding of
// the factor uses as reference: the `reference_levels` option, or the first
// level). The complete one is the smooth without `by` if there is one,
// otherwise the first by-factor smooth in the formula. So
//   y ~ g + s(x) + s(x, by=g)
// gives the curve of the reference level of g (s(x)) and the differences of
// the other levels from it (s(x):g[b-a]), and
//   y ~ g + h + s(x, by=g) + s(x, by=h)
// a complete curve for each level of g and the differences between the
// levels of h (Wieling 2018, m9.ord). This is mgcv's model with the later
// factors ordered (reference level first, treatment contrasts): smoothCon
// builds no by smooth for the first level of an ordered factor. As for every
// factor by, each difference curve is centred over the whole data (sum over
// all rows of the unmultiplied basis = 0), so the heights of the levels are
// carried by the parametric terms. With unordered factors these formulas
// would not be identifiable (the straight line in x would be in the
// complete smooth and in the sum of the level curves of each other one).
//
// The rule only decides which smooths are difference smooths and which
// level they leave out (returned per smooth term, empty for the others);
// the construction (fit_impl, by-factor slices) only reads the result, so
// an explicit marker in the formula could replace this rule without
// touching it.
static std::vector<String> difference_smooth_references(const Formula &formula, const DataTable &data,
                                                        const std::vector<intptr_t> &rows,
                                                        const FactorCoding &coding)
{
	std::vector<String> refs((size_t) formula.smooth.size());
	auto same_vars = [](const SmoothTerm &a, const SmoothTerm &b) {
		auto ca = a.covariates(), cb = b.covariates();
		if (ca.size() != cb.size() || a.factor != b.factor) return false;
		for (intptr_t i = 0; i < ca.size(); i++)
			if (ca[i] != cb[i]) return false;
		return true;
	};
	auto factor_by = [&](const SmoothTerm &st) {
		if (!st.has_by()) return false;
		intptr_t bcol = find_column(data, st.by);
		return bcol >= 0 && !is_numeric_column(data, bcol, rows);
	};
	for (intptr_t i = 0; i < formula.smooth.size(); i++)
	{
		auto &st = formula.smooth[i];
		if (st.basis == "re" || !factor_by(st)) continue;
		bool complete_elsewhere = false;
		for (intptr_t j = 0; j < formula.smooth.size() && !complete_elsewhere; j++)
		{
			auto &o = formula.smooth[j];
			if (j == i || o.basis != st.basis || !same_vars(o, st)) continue;
			// A smooth without by is the complete one; otherwise an earlier by-factor smooth.
			complete_elsewhere = !o.has_by() || (j < i && factor_by(o));
		}
		if (!complete_elsewhere) continue;
		intptr_t bcol = find_column(data, st.by);
		auto levels = extract_levels(data, bcol, rows, coding.reference(st.by));
		if (levels.size() >= 2) refs[(size_t) i] = levels[0];
	}
	return refs;
}

// The label of one block of columns of a smooth term, as the summary,
// smooth_names and the coefficient names spell it (see smooth_term_label in
// predict.cpp, which must give the same for a fitted term): s(x), s(x:a)
// for the slice of level a of an ordinary by-factor smooth, s(x):g[b-a]
// for the difference smooth of level b from the reference level a, s(x):z
// for a smooth with a numeric by-variable z.
static String smooth_slice_label(const SmoothTerm &st, const String &level, const String &difference_from)
{
	if (st.is_factor_smooth())
	{
		// A random smooth: s(x, g, bs=fs), with ":h[a]" for the slice of level
		// a of a by-factor h and ":h[b-a]" for a difference (see
		// smooth_term_label in predict.cpp).
		String l("s(");
		l.append(st.variable);
		l.append(", ");
		l.append(st.factor);
		l.append(factor_smooth_label_tail(st.fs_version()));
		if (!level.empty())
		{
			l.append(":");
			l.append(st.by);
			l.append("[");
			l.append(level);
			if (!difference_from.empty()) { l.append("-"); l.append(difference_from); }
			l.append("]");
		}
		return l;
	}
	String l(st.head());
	l.append(st.variable);
	if (!difference_from.empty())
	{
		l.append("):");
		l.append(st.by);
		l.append("[");
		l.append(level);
		l.append("-");
		l.append(difference_from);
		l.append("]");
		return l;
	}
	if (!level.empty())
	{
		l.append(":");
		l.append(level);
	}
	if (st.basis == "re") l.append(st.has_by() ? String("):") + st.by : String(", bs=re)"));
	else if (st.has_by() && level.empty()) l.append(String("):") + st.by);   // numeric by: s(x):z
	else l.append(")");
	return l;
}

// Random smooths s(x, g, bs=fs): mgcv accepts the numeric variable and the
// factor in either order. The parser keeps the order written; here the
// numeric one is put first (SmoothTerm::variable, the factor in `factor`),
// from the cells of the table (missing cells ignored), so that the rest of
// the fit, the formula saved with the model and its consumers see one
// order. A term with two numeric or two categorical variables is refused.
static Formula order_factor_smooths(const Formula &formula, const DataTable &data)
{
	Formula f = formula;
	std::vector<intptr_t> all_rows((size_t) data.row_count());
	std::iota(all_rows.begin(), all_rows.end(), 0);
	for (intptr_t i = 0; i < f.smooth.size(); i++)
	{
		auto &st = f.smooth[i];
		if (!st.is_factor_smooth()) continue;
		intptr_t a = find_column(data, st.variable), b = find_column(data, st.factor);
		if (a < 0) throw error("Smooth variable '%' not found in data", st.variable);
		if (b < 0) throw error("Smooth variable '%' not found in data", st.factor);
		bool na = is_numeric_column(data, a, all_rows), nb = is_numeric_column(data, b, all_rows);
		if (na && nb)
			throw error("The random smooth % needs a numeric variable and a categorical one (the grouping factor), "
			            "but '%' and '%' are both numeric. If one of them identifies groups (speakers, words), code "
			            "its levels as text", st.to_string(), st.variable, st.factor);
		if (!na && !nb)
			throw error("The random smooth % needs a numeric variable (the covariate of the curves) and a categorical "
			            "one, but '%' and '%' are both categorical", st.to_string(), st.variable, st.factor);
		if (!na) std::swap(st.variable, st.factor);
	}
	return f;
}

static void resolve_default_priors(PriorSpec &priors, const DesignMatrix &dm, const Formula &formula,
                                   const String &family);
static void resolve_random_effect_priors(PriorSpec &priors, const std::vector<GroupingInfo> &groups);


// =====================================================================
// The range of the Bayesian method (fix batch 30)
// =====================================================================
//
// A random term with q correlated effects per group has q variances and
// q(q − 1)/2 correlations, all of them hyperparameters integrated over
// (inla_hyper_rule in mixed_model.cpp). The integration degraded as they grew
// in number, whatever terms they came from, and results with many of them had
// not been compared with Stan: hence a warning, by a rule on their total (fix
// batch 30b, the author's decision), 10 or more variance and correlation
// parameters in the random terms, as many as one term of four correlated
// effects. Since 2027-01-01 the integration follows the shape of the posterior
// from 10 hyperparameters on (SHAPED_FROM in mixed_model.cpp), and the results
// of the Gaussian, binomial and Poisson families have been compared with Stan
// well beyond that: the limit now depends on the family
// (uncompared_random_params). The residual variance and the parameters of the
// family do not count.

// Random terms with the same grouping factor must not share a direction. If a
// combination of the columns of one term equals, in every row, a combination
// of the columns of the others, the part of the covariance of the group along
// that direction can be moved from one term to the other without changing the
// likelihood: the variances of these terms are not identified, and effects
// written in separate terms are not the uncorrelated effects that the formula
// seems to state. The usual case is (1 | g) + (0 + a | g) with a factor a,
// whose indicator columns (one per level) add up to the intercept: with two
// levels, an intercept variance of 1 with the covariance matrix [2 0; 0 2] of
// the levels and an intercept variance of 0.5 with [2.5 0.5; 0.5 2.5] are the
// same model (external review of the manual, 2026-12-20). Likewise
// (1 | g) + (1 | g) and (1 + x | g) + (0 + x | g). The fit is refused with an
// error that names the combination, as it is for dependent columns within one
// term (build_grouping). Terms have the same grouping factor if they divide
// the rows into the same groups, whatever the name ((1 | a:b) and (1 | b:a)).
static void check_random_terms(const Formula &formula, const std::vector<GroupingInfo> &groups)
{
	const size_t G = std::min(groups.size(), (size_t) formula.random.size());
	if (G < 2) return;

	auto same_groups = [](const GroupingInfo &a, const GroupingInfo &b) {
		if (a.nlevels != b.nlevels || a.indices.size() != b.indices.size()) return false;
		std::vector<intptr_t> to_b((size_t) a.nlevels, -1);
		for (size_t i = 0; i < a.indices.size(); i++)
		{
			intptr_t &m = to_b[(size_t) a.indices[i]];
			if (m < 0) m = b.indices[i];
			else if (m != b.indices[i]) return false;
		}
		return true;
	};

	std::vector<bool> seen(G, false);
	for (size_t g = 0; g < G; g++)
	{
		if (seen[g]) continue;
		std::vector<size_t> members{g};
		for (size_t h = g + 1; h < G; h++)
		{
			if (!seen[h] && same_groups(groups[g], groups[h]))
			{
				members.push_back(h);
				seen[h] = true;
			}
		}
		if (members.size() < 2) continue;

		const size_t n = groups[g].indices.size();
		intptr_t q = 0;
		for (size_t m : members) q += groups[m].nterms;
		Eigen::MatrixXd Z((Eigen::Index) n, (Eigen::Index) q);
		std::vector<std::string> terms, names;
		std::vector<size_t> owner;
		intptr_t col = 0;
		for (size_t m : members)
		{
			const GroupingInfo &gi = groups[m];
			terms.push_back(str_of(formula.random[(intptr_t) m].to_string()));
			for (intptr_t t = 0; t < gi.nterms; t++, col++)
			{
				for (size_t i = 0; i < n; i++) Z((Eigen::Index) i, col) = gi.Z_design[i * (size_t) gi.nterms + (size_t) t];
				names.push_back(str_of(gi.term_names[t]));
				owner.push_back(terms.size() - 1);
			}
		}
		auto rr = design_rank(Z);
		if (rr.rank >= q) continue;

		// A column name that occurs in several terms is followed by its term
		// (and by the position of the term, if two terms are written alike).
		std::vector<std::string> shown = names;
		for (size_t c = 0; c < names.size(); c++)
		{
			if (std::count(names.begin(), names.end(), names[c]) < 2) continue;
			shown[c] = names[c] + " in " + terms[owner[c]];
			if (std::count(terms.begin(), terms.end(), terms[owner[c]]) > 1)
				shown[c] += " (term " + std::to_string(owner[c] + 1) + ")";
		}

		// The usual case: a factor in a term without an intercept, next to a
		// term with the intercept.
		bool any_intercept = false;
		std::string factor_term, factor_name;
		for (size_t k = 0; k < members.size(); k++)
		{
			const RandomTerm &rt = formula.random[(intptr_t) members[k]];
			const GroupingInfo &gi = groups[members[k]];
			if (rt.intercept) { any_intercept = true; continue; }
			if (!factor_term.empty() || gi.term_factor.size() != (size_t) gi.nterms) continue;
			for (intptr_t s = 0; s < rt.slopes.size() && factor_term.empty(); s++)
			{
				// A slope with one variable whose columns are those of a factor.
				if (rt.slopes[s].variables.size() != 1) continue;
				const std::string var = str_of(rt.slopes[s].variables[0]);
				for (intptr_t t = 0; t < gi.nterms; t++)
				{
					const auto &fp = gi.term_factor[(size_t) t];
					if (fp.size() == 1 && gi.term_numeric[(size_t) t].empty() && fp[0].compare(0, var.size() + 1, var + "[") == 0)
					{
						factor_term = terms[k];
						factor_name = str_of(rt.slopes[s].to_string());
						break;
					}
				}
			}
		}

		std::string list;
		for (size_t k = 0; k < terms.size(); k++)
			list += (k == 0 ? "" : k + 1 == terms.size() ? " and " : ", ") + terms[k];
		const std::string group = str_of(formula.random[(intptr_t) g].to_string());
		const size_t bar = group.rfind(" | ");
		const std::string by = bar == std::string::npos ? std::string("g") : group.substr(bar + 3, group.size() - bar - 4);
		std::string msg = "The random-effects terms " + list + " have the same grouping factor, and their " +
		                  std::to_string(q) + " columns have rank " + std::to_string(rr.rank) +
		                  ": some of them are combinations of the others, so the variances of these terms cannot be "
		                  "told apart:" + format_lines(rr, shown) + "\n";
		if (any_intercept && !factor_term.empty())
			msg += "In a term without an intercept, a factor has one column per level, and these columns add up to "
			       "the intercept: " + factor_term + " already contains the random intercept, with its correlations. "
			       "Write (1 + " + factor_name + " | " + by + ") for an intercept and effects of '" + factor_name +
			       "' that may be correlated. For uncorrelated effects, code the contrasts of the factor as numeric "
			       "columns (0 and 1 for a factor with two levels) and write each of them in a term of its own: (1 | " +
			       by + ") + (0 + x | " + by + ").";
		else
			msg += "An effect may be written in one term only for a given grouping factor: remove it from the other "
			       "terms, or merge the terms (the effects of one term may be correlated).";
		throw error(msg);
	}
}

// The warning of a Bayesian mixed model whose random terms have
// more variance and correlation parameters in total than those of its family
// that were compared with a sampler, or an empty string. One line (the summary prints a warning per line). Every
// term is named, the largest first, with its variances, correlations and
// effects.
static String bayesian_range_warning(const Formula &formula, const std::vector<GroupingInfo> &groups, const String &family)
{
	const size_t G = std::min(groups.size(), (size_t) formula.random.size());
	intptr_t total = 0;
	std::vector<size_t> order;
	for (size_t g = 0; g < G; g++)
	{
		total += groups[g].nterms * (groups[g].nterms + 1) / 2;
		order.push_back(g);
	}
	const intptr_t limit = uncompared_random_params(family);
	if (total < limit) return String();
	std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return groups[a].nterms > groups[b].nterms; });

	auto count = [](intptr_t k, const char *one, const char *many) {
		return k == 1 ? std::string("one ") + one : std::to_string(k) + " " + many;
	};
	std::string parts, example;
	bool any_correlated = false;
	for (size_t g : order)
	{
		const GroupingInfo &gi = groups[g];
		const intptr_t q = gi.nterms;
		const RandomTerm &rt = formula.random[(intptr_t) g];
		const std::string term = str_of(rt.to_string());
		std::string part;
		if (q == 1)
		{
			part = count(1, "variance", "variances");
		}
		else
		{
			std::string effects;
			for (intptr_t t = 0; t < gi.term_names.size(); t++)
			{
				if (t > 0) effects += ", ";
				effects += str_of(gi.term_names[t]);
			}
			part = count(q, "variance", "variances") + " and " + count(q * (q - 1) / 2, "correlation", "correlations") +
			       " of " + effects;
		}
		if (G == 1)
			parts = "The random term " + term + " has " + std::to_string(total) +
			        " variance and correlation parameters: " + part;
		else
			parts += (parts.empty() ? "" : "; ") + std::to_string(q * (q + 1) / 2) + " in " + term + ", " + part;
		if (q >= 2) any_correlated = true;
		if (example.empty() && q >= 2 && gi.term_factor.size() == (size_t) q && gi.term_numeric.size() == (size_t) q)
		{
			// "(1 | g) + (0 + x | g)", with the term's own group and first
			// numeric slope ("(0 + x | g) + (0 + z | g)" for a term without an
			// intercept). The effects of a factor give no example: in a term
			// of its own, a factor has one column per level, which contain
			// the intercept (check_random_terms).
			std::vector<std::string> numeric;
			for (intptr_t t = 0; t < q; t++)
				if (gi.term_factor[(size_t) t].empty() && !gi.term_numeric[(size_t) t].empty())
					numeric.push_back(str_of(gi.term_names[t]));
			const size_t bar = term.rfind(" | ");
			const std::string group = bar == std::string::npos ? str_of(rt.group) : term.substr(bar + 3, term.size() - bar - 4);
			if (rt.intercept && !numeric.empty())
				example = "(1 | " + group + ") + (0 + " + numeric[0] + " | " + group + ")";
			else if (!rt.intercept && numeric.size() >= 2)
				example = "(0 + " + numeric[0] + " | " + group + ") + (0 + " + numeric[1] + " | " + group + ")";
		}
	}
	std::string msg = G == 1 ? parts : "The random terms have " + std::to_string(total) +
	                                   " variance and correlation parameters in all: " + parts;
	msg += ". Results with " + std::to_string(limit) + " or more variance and correlation parameters in the "
	       "random terms have not been compared with a sampler: if a conclusion rests on them, confirm them with one (brms, "
	       "for instance). ";
	if (!example.empty())
		msg += "Drop the slopes that the design does not call for, or their correlations: effects written in separate "
		       "terms are uncorrelated, as in " + example + ".";
	else if (any_correlated)
		msg += "Drop the slopes that the design does not call for. The correlations of the effects of a factor can only "
		       "be dropped by coding its contrasts as numeric columns, each written in a term of its own.";
	else
		msg += "Drop the random terms that the design does not call for.";
	return String(msg.data(), (intptr_t) msg.size());
}

// The warning of a Bayesian mixed model whose random-effect priors were set by
// the user, with a random slope on a predictor far from zero
// (far_predictor_of_user_priors), or an empty string. The posterior is that of
// the model, but such a prior is on the effects at zero and says much more than
// it seems to: on 30 speakers and a year near 1962, with a true SD of 0.04 for
// the slope, the default priors give 0.043 and an LKJ(1) prior set by the user
// 0.0008. `notice`: the shorter text shown before the fit.
static String user_priors_at_zero_warning(const std::vector<GroupingInfo> &groups, const PriorSpec &priors, intptr_t n,
                                          bool notice)
{
	const auto far = far_predictor_of_user_priors(groups, priors, n);
	if (!far) return String();
	const std::string where = "the predictor '" + far->predictor + "' of the random slopes of '" + far->group +
	                          "' is far from zero";
	const std::string msg = notice
		? "The priors of the random effects were set by the user and apply to the effects at zero, but " + where +
		  ". Such priors pull the standard deviation of the slope toward zero unless this predictor is centered."
		: "The priors of the random effects were set by the user and apply to the effects at zero, but " + where +
		  ". Such priors pull the standard deviation of the slope toward zero, even if they are wide. Center this "
		  "predictor, or use the default priors, which apply to the effects at the mean of the predictors.";
	return String(msg.data(), (intptr_t) msg.size());
}

// The order of the time of a Bayesian mixed fit, in seconds, from its family,
// the number d of its hyperparameters and the number n of its rows. The
// Gaussian fit has closed forms given the hyperparameters and stays within
// seconds (1.5 s with ten correlated effects on 2,000 rows); in the other
// families every point of the search of the mode, of its Hessian and of the
// integration solves an inner Laplace problem (the Student t fits from four
// starting points), and the time grew as about k d^1.5 (n / 2000)^0.65 (one
// core; the table of fix batch 30, 2,000 rows unless stated: binomial 33 s
// for d = 15, 56 s for d = 21, 145 s for d = 36, 433 s for d = 55, and 80 s
// for d = 15 on 8,000 rows; beta 43 s for d = 11, 103 s for d = 22; Student
// t 38 s for d = 5, 134 s for d = 12). Poisson is taken as binomial and the
// negative binomial as beta (not measured). A rough guide, for the notice
// below.
static constexpr double BAYES_COST_K_GLM = 0.6;       // binomial, Poisson
static constexpr double BAYES_COST_K_DISP = 1.1;      // beta, negative binomial
static constexpr double BAYES_COST_K_STUDENT = 3.3;   // Student t
static constexpr double BAYES_NOTICE_SECONDS = 120.0;

static double bayesian_cost_seconds(const String &family, intptr_t d, intptr_t n)
{
	if (family == "gaussian") return 0.0;
	const double k = (family == "binomial" || family == "poisson") ? BAYES_COST_K_GLM
	                 : family == "student"                         ? BAYES_COST_K_STUDENT
	                                                               : BAYES_COST_K_DISP;
	return k * std::pow((double) d, 1.5) * std::pow((double) n / 2000.0, 0.65);
}

// The notice of a Bayesian mixed fit that is likely to take two minutes or more
// (bayesian_cost_seconds), or an empty string.
static String bayesian_cost_notice(const String &family, const std::vector<GroupingInfo> &groups, intptr_t n)
{
	intptr_t d_re = 0, qmax = 0;
	for (auto &gi : groups)
	{
		d_re += gi.nterms * (gi.nterms + 1) / 2;
		qmax = std::max(qmax, gi.nterms);
	}
	const intptr_t d_disp = family == "student" ? 2 : (family == "binomial" || family == "poisson") ? 0 : 1;
	const intptr_t d = d_re + d_disp;
	const double secs = bayesian_cost_seconds(family, d, n);
	if (secs < BAYES_NOTICE_SECONDS) return String();
	// (The estimate is an order: it was within 10 % of the time measured for
	// d ≤ 36 and 45 % short for d = 55.)
	const char *order = secs < 180.0 ? "a few minutes" : secs < 900.0 ? "several minutes"
	                                                                  : "a quarter of an hour or more";
	std::string msg = "This Bayesian model has " + std::to_string(d_re) + " variance and correlation parameters in its "
	                  "random terms (up to " + std::to_string(qmax) + " correlated effects per group), all integrated "
	                  "over: the fit may take " + order + ". Simplifying the random terms (dropping the slopes that "
	                  "the design does not call for, or their correlations) makes it much faster.";
	return String(msg.data(), (intptr_t) msg.size());
}

// The notice hook of the calling thread (FitNoticeScope).
static thread_local FitNoticeScope::Hook fit_notice_hook;

FitNoticeScope::FitNoticeScope(Hook hook) : m_previous(std::move(fit_notice_hook))
{
	fit_notice_hook = std::move(hook);
}

FitNoticeScope::~FitNoticeScope()
{
	fit_notice_hook = std::move(m_previous);
}

// Units that an offset spans over the rows of the fit, on the log or logit scale
// of the link. 0 without an offset, and for the families with an identity link
// (Gaussian, Student t), whose offset is in the units of the response.
static double offset_link_span(const String &family, const Array<double> &off)
{
	if (off.empty() || family == "gaussian" || family == "student") return 0.0;
	double lo = std::numeric_limits<double>::infinity(), hi = -lo;
	for (intptr_t i = 0; i < off.size(); i++)
	{
		lo = std::min(lo, off[i]);
		hi = std::max(hi, off[i]);
	}
	return hi - lo;
}

// An offset that spans more than this carries a warning, whatever the engine: it
// is most likely not on the scale of the link. The logarithms of legitimate
// exposures can span more than 10 units (populations from 100 to 10 million:
// 11.5), but 20 units are a factor of 5e8 between two exposures, while a
// duration in ms whose logarithm was not taken spans tens or hundreds.
constexpr double OFFSET_SPAN_WARNING = 20.0;

// The same for a fit that has failed (with_offset_hint). It can be lower: the
// sentence only points to a possible cause of an error, and no valid fit gets it.
constexpr double OFFSET_SPAN_HINT = 10.0;

static bool is_logit_family(const String &family);

// The start of the warning, by which fit() finds it again.
static const char *const OFFSET_WARNING_START = "The offset '";

static void add_offset_warning(Model &model, const Formula &formula, const String &family, const Array<double> &off)
{
	const double span = offset_link_span(family, off);
	if (!(span > OFFSET_SPAN_WARNING)) return;
	const bool logit = is_logit_family(family);
	String msg(OFFSET_WARNING_START);
	msg.append(formula.offset);
	msg.append(String::format(
		"' spans %.3g units on the scale of the link (%s), so that %s differ between observations by a factor of up to "
		"10^%.0f before any predictor is considered. Check that it is on this scale%s",
		span, logit ? "logit" : "log", logit ? "the odds of the expected response" : "the expected counts", span / M_LN10,
		logit ? ", and not in the units of a measurement such as a duration."
		      : ": the logarithm of a duration or of a number of words, for example, and not the value itself."));
	if (!model.fit_warning.empty())
		msg.append(String("\n") + model.fit_warning);
	else if (!model.converged)
		// The report and the post hoc functions only say it when there is no warning.
		msg.append("\nThe fit did not converge: the estimates may be unreliable.");
	model.fit_warning = std::move(msg);
}

// Put the warning about the offset before the others again, once the posterior of
// a Bayesian fit has added its own (bayesian_adjust can put one first): it
// names the likely cause of the others.
static void offset_warning_first(Model &model)
{
	const std::string w = str_of(model.fit_warning);
	const size_t start = w.find(std::string("\n") + OFFSET_WARNING_START);
	if (start == std::string::npos) return;
	const size_t end = std::min(w.find('\n', start + 1), w.size());
	const std::string moved = w.substr(start + 1, end - start - 1) + "\n" + w.substr(0, start) + w.substr(end);
	model.fit_warning = String(moved.data(), (intptr_t) moved.size());
}

// Run a fit of the mixed-model engine. When it cannot be made and the model has
// an offset that spans more than OFFSET_SPAN_HINT units, its message, which looks
// for the cause in the random effects or the priors, comes after one about the
// offset.
template <class Fit>
static Model with_offset_hint(const Formula &formula, const String &family, const Array<double> &off, Fit &&run)
{
	const double span = offset_link_span(family, off);
	if (!(span > OFFSET_SPAN_HINT)) return run();
	try
	{
		return run();
	}
	catch (const std::runtime_error &e)
	{
		const std::string msg = e.what();
		if (msg.find("The model could not be fitted") != 0 && msg.find("Bayesian integration over the hyperparameters failed") != 0)
			throw;
		throw error("%", String((std::string("The offset '") + formula.offset.data() + "' spans " + String::format("%.3g", span).data()
		                         + " units on the scale of the link, which may be the cause of this error: check that it is on that scale "
		                         "(the logarithm of a duration, for example, not the duration itself). " + msg).c_str()));
	}
}

// `resolve`, for a Bayesian fit: the prior specification whose automatic
// priors are set from the design once it is built (resolve_default_priors),
// before any engine runs. When `priors` is given it points to the same
// object, so that the engines see the priors so resolved.
static Model fit_impl(const DataTable &data, const Formula &formula_in, const String &family,
                       const FactorCoding &coding,
                       FittingCallback progress,
                       const PriorSpec *priors,
                       int max_iter,
                       const FitOptions *opts = nullptr,
                       PriorSpec *resolve = nullptr)
{
	const Formula formula = order_factor_smooths(formula_in, data);
	if (formula.response.empty()) {
		throw error("Formula has no response variable");
	}
	if (formula.fixed.empty() && !formula.intercept) {
		throw error("Formula has no terms (no fixed effects and no intercept)");
	}
	if (data.row_count() == 0) {
		throw error("Data table is empty");
	}

	// The method of a GAM is the criterion that selects its smoothing
	// parameters (audit A4-F4, A4-F8): REML (the default), ML (mgcv's
	// method = "ML", for comparing models by their ML scores) or GCV (GCV for
	// the Gaussian family, UBRE for Poisson and binomial). GCV asked
	// for a model without smooth terms is ignored with a note (the model's
	// default method is used), as REML asked for a model it does not apply
	// to is coerced to ML with one.
	FitOptions opts_without_gcv;
	bool gcv_ignored = false;
	if (opts && opts->method == Method::GCV && !formula.has_smooth_terms())
	{
		opts_without_gcv = *opts;
		opts_without_gcv.method.reset();
		opts = &opts_without_gcv;
		gcv_ignored = true;
	}

	// ── Validate random effects (current limitations) ────────────────

	if (formula.has_random_effects())
	{
		for (intptr_t i = 0; i < formula.random.size(); i++)
		{
			auto &rt = formula.random[i];
			if (!rt.intercept && rt.slopes.empty()) {
				throw error("Random-effects term must include an intercept or at least one slope");
			}
		}
	}

	// ── Collect all column indices used by the formula ────────────────

	std::vector<intptr_t> all_col_indices;

	// Response
	intptr_t resp_col = find_column(data, formula.response);
	if (resp_col < 0) {
		throw error("Response variable '%' not found in data", formula.response);
	}
	all_col_indices.push_back(resp_col);

	// Fixed effects variables
	for (intptr_t i = 0; i < formula.fixed.size(); i++)
	{
		auto &ft = formula.fixed[i];
		for (intptr_t j = 0; j < ft.variables.size(); j++)
		{
			intptr_t col = find_column(data, ft.variables[j]);
			if (col < 0) {
				throw error("Variable '%' not found in data", ft.variables[j]);
			}
			// Avoid duplicates
			bool found = false;
			for (intptr_t c : all_col_indices)
			{
				if (c == col) { found = true; break; }
			}
			if (!found) {
				all_col_indices.push_back(col);
			}
		}
	}

	// Random effects variables
	for (intptr_t i = 0; i < formula.random.size(); i++)
	{
		auto &rt = formula.random[i];

		// Collect grouping-factor columns. For synthetic groups we add
		// every component column; for plain groups, just the one.
		std::vector<String> group_components;
		if (rt.is_synthetic_group)
		{
			intptr_t start = 0;
			intptr_t n = rt.group.size();
			const char *gdata = rt.group.data();
			for (intptr_t k = 0; k <= n; k++)
			{
				if (k == n || gdata[k] == ':')
				{
					if (k > start) {
						group_components.push_back(String(gdata + start, k - start));
					}
					start = k + 1;
				}
			}
		}
		else
		{
			group_components.push_back(rt.group);
		}

		for (auto &gname : group_components)
		{
			intptr_t gcol = find_column(data, gname);
			if (gcol < 0) {
				throw error("Grouping variable '%' not found in data", gname);
			}
			bool found = false;
			for (intptr_t c : all_col_indices)
			{
				if (c == gcol) { found = true; break; }
			}
			if (!found) {
				all_col_indices.push_back(gcol);
			}
		}

		for (intptr_t j = 0; j < rt.slopes.size(); j++)
		{
			auto &st = rt.slopes[j];
			for (intptr_t v = 0; v < st.variables.size(); v++)
			{
				intptr_t scol = find_column(data, st.variables[v]);
				if (scol < 0) {
					throw error("Variable '%' not found in data", st.variables[v]);
				}
				bool found2 = false;
				for (intptr_t c : all_col_indices)
				{
					if (c == scol) { found2 = true; break; }
				}
				if (!found2) {
					all_col_indices.push_back(scol);
				}
			}
		}
	}

	// Smooth term variables (every margin of a te() term)
	for (intptr_t i = 0; i < formula.smooth.size(); i++)
	{
		auto cov = formula.smooth[i].covariates();
		bool found = false;
		for (intptr_t v = 0; v < cov.size(); v++)
		{
			intptr_t scol = find_column(data, cov[v]);
			if (scol < 0) {
				throw error("Smooth variable '%' not found in data", cov[v]);
			}
			found = false;
			for (intptr_t c : all_col_indices)
			{
				if (c == scol) { found = true; break; }
			}
			if (!found) {
				all_col_indices.push_back(scol);
			}
		}

		// The grouping factor of a random smooth.
		if (formula.smooth[i].is_factor_smooth())
		{
			intptr_t gcol = find_column(data, formula.smooth[i].factor);
			if (gcol < 0) {
				throw error("Smooth variable '%' not found in data", formula.smooth[i].factor);
			}
			if (std::find(all_col_indices.begin(), all_col_indices.end(), gcol) == all_col_indices.end())
				all_col_indices.push_back(gcol);
		}

		// Also collect the by-variable if present.
		if (!formula.smooth[i].by.empty())
		{
			intptr_t bcol = find_column(data, formula.smooth[i].by);
			if (bcol < 0) {
				throw error("By-variable '%' not found in data", formula.smooth[i].by);
			}
			found = false;
			for (intptr_t c : all_col_indices)
			{
				if (c == bcol) { found = true; break; }
			}
			if (!found) {
				all_col_indices.push_back(bcol);
			}
		}
	}

	// Offset column
	if (formula.has_offset())
	{
		intptr_t off_col = find_column(data, formula.offset);
		if (off_col < 0) {
			throw error("Offset variable '%' not found in data", formula.offset);
		}
		bool found = false;
		for (intptr_t c : all_col_indices)
		{
			if (c == off_col) { found = true; break; }
		}
		if (!found) {
			all_col_indices.push_back(off_col);
		}
	}

	// ── AR(1) residuals: validation and series columns ──────────────

	const ArSpec *ar = (opts && opts->ar.active()) ? &opts->ar : nullptr;
	intptr_t ar_start_col = -1, ar_series_col = -1, ar_time_col = -1;
	if (ar)
	{
		if (priors) {
			throw error("AR(1) residuals are not available for Bayesian models: "
			            "fit the model with frequentist estimation instead");
		}
		if (family != "gaussian") {
			throw error("AR(1) residuals are only available for the Gaussian family (got '%'). "
			            "mgcv's bam() also ignores rho for non-Gaussian models, except with discrete = TRUE", family);
		}
		if (!formula.has_smooth_terms()) {
			throw error("AR(1) residuals are only available for GAMs (formulas with at least one s() term)");
		}
		if (!ar->estimate && !(std::abs(ar->rho) < 1.0)) {
			throw error("The AR(1) coefficient rho must lie strictly between -1 and 1 (got %)", ar->rho);
		}
		if (!ar->start.empty() && !ar->series.empty()) {
			throw error("AR(1) series: give either a start column (\"ar_start\") or a series column "
			            "(\"series\"), not both");
		}
		if (!ar->time.empty() && ar->series.empty()) {
			throw error("AR(1) series: a time column (\"time\") requires a series column (\"series\")");
		}
		auto add_col = [&](const String &name, const char *what) -> intptr_t {
			if (name.empty()) return -1;
			intptr_t col = find_column(data, name);
			if (col < 0) throw error("AR(1) % column '%' not found in data", what, name);
			if (std::find(all_col_indices.begin(), all_col_indices.end(), col) == all_col_indices.end())
				all_col_indices.push_back(col);
			return col;
		};
		ar_start_col = add_col(ar->start, "start");
		ar_series_col = add_col(ar->series, "series");
		ar_time_col = add_col(ar->time, "time");
	}

	// ── Complete cases ───────────────────────────────────────────────

	auto rows = find_complete_rows(data, all_col_indices);

	if (rows.empty()) {
		throw error("No complete observations (all rows have missing values)");
	}

	// With a time column, fit the rows sorted by series (in order of first
	// appearance) and by time within each series. Otherwise data order is
	// used, as in mgcv, where AR.start refers to the rows as they are.
	//
	// The AR(1) model takes two successive rows of a series as one step apart,
	// whatever their times (as mgcv's bam(rho, AR.start), with which the fit
	// agrees to six digits on series with gaps). With a time column the series
	// for which this is wrong can be told, and the fit warns about them
	// (external audit of 2026-12-28: with frames 4 to 11 of 16 missing in every
	// series and ρ = 0.85, the correlation across the gap is 0.85⁹ = 0.23, not
	// 0.85; the standard error of a difference between two conditions in the
	// slope of the trajectory was 0.31 for a true 0.53, and a test at 5 %
	// rejected a true null hypothesis in 133 of 500 simulations):
	//   - a gap: a step of more than AR_GAP_RATIO times the usual step of the
	//     series, the lower median of its positive steps (so that the limit
	//     does not depend on the unit of time, nor on the number of points of
	//     the other series when time is normalised within each series);
	//   - several rows at the same time, the sign of a series column that
	//     does not tell the trajectories apart.
	intptr_t ar_timed_series = 0, ar_gap_series = 0, ar_tied_series = 0;
	double ar_largest_gap = 0.0;
	if (ar_time_col >= 0)
	{
		std::map<std::string, intptr_t> series_rank;
		std::vector<std::pair<intptr_t, double>> keys(data.row_count(), {0, 0.0});
		for (intptr_t r : rows)
		{
			String id = data.get_cell(r, ar_series_col);
			auto it = series_rank.emplace(std::string(id.data(), id.size()), (intptr_t) series_rank.size()).first;
			double t = data.get_number(r, ar_time_col);
			if (!std::isfinite(t)) {
				throw error("AR(1) time column '%' must be numeric (row %)", ar->time, r + 1);
			}
			keys[r] = {it->second, t};
		}
		std::stable_sort(rows.begin(), rows.end(), [&](intptr_t a, intptr_t b) { return keys[a] < keys[b]; });

		constexpr double AR_GAP_RATIO = 1.5;
		std::vector<double> steps;
		auto close_series = [&]() {
			ar_timed_series++;
			const bool tied = std::find(steps.begin(), steps.end(), 0.0) != steps.end();
			if (tied) ar_tied_series++;
			steps.erase(std::remove(steps.begin(), steps.end(), 0.0), steps.end());
			if (steps.size() >= 2)
			{
				std::sort(steps.begin(), steps.end());
				const double ratio = steps.back() / steps[(steps.size() - 1) / 2];
				if (ratio > AR_GAP_RATIO)
				{
					ar_gap_series++;
					ar_largest_gap = std::max(ar_largest_gap, ratio);
				}
			}
			steps.clear();
		};
		for (size_t i = 1; i < rows.size(); i++)
		{
			if (keys[rows[i]].first != keys[rows[i - 1]].first) close_series();
			else steps.push_back(keys[rows[i]].second - keys[rows[i - 1]].second);
		}
		close_series();
	}

	// First row of each AR(1) series, as 0-based indices into `rows`. With no
	// series column, a table whose rows come in series (a long-layout
	// concordance: one series per match) supplies them.
	const bool use_table_series = ar && ar_start_col < 0 && ar_series_col < 0
	                              && !rows.empty() && data.row_series(rows[0]) >= 0;
	std::vector<intptr_t> ar_starts;
	// Series column without a time column: a value that comes back after its
	// run has ended means the rows of a series are not contiguous (audit
	// A4-F6). Counted here and warned about after the fit.
	intptr_t ar_series_values = 0;
	String ar_first_broken_series;
	if (ar && ar_series_col >= 0 && ar_time_col < 0 && !rows.empty())
	{
		std::set<std::string> closed;
		std::set<std::string> seen;
		String prev = data.get_cell(rows[0], ar_series_col);
		seen.emplace(prev.data(), (size_t) prev.size());
		for (size_t i = 1; i < rows.size(); i++)
		{
			String cur = data.get_cell(rows[i], ar_series_col);
			if (cur == prev) continue;
			closed.emplace(prev.data(), (size_t) prev.size());
			std::string key(cur.data(), (size_t) cur.size());
			if (closed.count(key) && ar_first_broken_series.empty()) ar_first_broken_series = cur;
			seen.insert(std::move(key));
			prev = cur;
		}
		ar_series_values = (intptr_t) seen.size();
	}
	if (ar)
	{
		ar_starts.push_back(0);
		for (size_t i = 1; i < rows.size(); i++)
		{
			bool st = false;
			if (ar_start_col >= 0)
			{
				// The mark of a series whose first rows are incomplete is on a row that is left out: the first complete row
				// that follows starts the series (audit N7). In mgcv, the mark is lost, which joins two series.
				for (intptr_t r = rows[i - 1] + 1; r <= rows[i] && !st; r++)
				{
					String cell = data.get_cell(r, ar_start_col).to_lower();
					bool ok = false;
					double v = cell.to_float(&ok);
					if (ok) st = (v != 0);
					else if (cell == "true" || cell == "t" || cell == "yes") st = true;
					else if (cell == "false" || cell == "f" || cell == "no") st = false;
					else if (r == rows[i]) {
						throw error("AR(1) start column '%' must be logical (TRUE/FALSE or 1/0); "
						            "found '%' at row %", ar->start, data.get_cell(r, ar_start_col), r + 1);
					}
				}
			}
			else if (ar_series_col >= 0)
			{
				st = data.get_cell(rows[i], ar_series_col) != data.get_cell(rows[i - 1], ar_series_col);
			}
			else if (use_table_series)
			{
				st = data.row_series(rows[i]) != data.row_series(rows[i - 1]);
			}
			if (st) ar_starts.push_back((intptr_t) i);
		}
	}

	// ── Values of the columns ────────────────────────────────────────
	//
	// A non-finite number, or a few stray text cells in a numeric column,
	// would otherwise turn a covariate into a factor or reach the engines.
	// Grouping factors and by-variables are categorical whatever their
	// cells, so they are not checked.
	{
		std::vector<intptr_t> checked;
		auto check = [&](const String &name, const char *what) {
			intptr_t col = find_column(data, name);
			if (col < 0 || std::find(checked.begin(), checked.end(), col) != checked.end()) return;
			checked.push_back(col);
			check_column_values(data, col, rows, what, coding.reference_levels.count(name) > 0);
		};
		if (formula.has_offset())
		{
			intptr_t off_col = find_column(data, formula.offset);
			auto cv = column_values(data, off_col, rows);
			if (cv.n_text > 0)
			{
				throw error("The offset '%' must be a numeric column, but % of the rows used contain text (%)",
				            formula.offset, cv.n_text, String(list_values(cv.text, 3).c_str()));
			}
			check(formula.offset, "the offset");
		}
		check(formula.response, "the response");
		for (intptr_t i = 0; i < formula.fixed.size(); i++)
			for (intptr_t j = 0; j < formula.fixed[i].variables.size(); j++)
				check(formula.fixed[i].variables[j], "a predictor");
		for (intptr_t i = 0; i < formula.random.size(); i++)
			for (intptr_t j = 0; j < formula.random[i].slopes.size(); j++)
				for (intptr_t v = 0; v < formula.random[i].slopes[j].variables.size(); v++)
					check(formula.random[i].slopes[j].variables[v], "a random slope");
		for (intptr_t i = 0; i < formula.smooth.size(); i++)
		{
			if (formula.smooth[i].basis == "re") continue;
			auto cov = formula.smooth[i].covariates();
			for (intptr_t v = 0; v < cov.size(); v++) check(cov[v], "a smooth term");
		}
	}

	// ── Reference levels ─────────────────────────────────────────────
	//
	// A reference level must be a level of a categorical variable among the
	// rows the model uses; otherwise the contrasts would silently be taken
	// against another level. With strict validation (the scripting fit()),
	// an entry for a variable that is not a categorical variable of the
	// formula is an error too; the analysis view shares its reference levels
	// among all its models, so it ignores those.
	{
		const bool strict = opts && opts->strict_reference_levels;
		for (auto &kv : coding.reference_levels)
		{
			const String &var = kv.first;
			const String &level = kv.second;
			bool factor_role = false, grouping = false, other = false;
			for (intptr_t i = 0; i < formula.fixed.size(); i++)
				factor_role = factor_role || formula.fixed[i].contains(var);
			for (intptr_t i = 0; i < formula.random.size(); i++)
			{
				auto &rt = formula.random[i];
				for (intptr_t j = 0; j < rt.slopes.size(); j++)
					factor_role = factor_role || rt.slopes[j].contains(var);
				Formula tmp;
				tmp.random.append(rt);
				auto vars = tmp.all_variables();
				for (intptr_t j = 0; j < vars.size(); j++) grouping = grouping || vars[j] == var;
			}
			for (intptr_t i = 0; i < formula.smooth.size(); i++)
			{
				auto &st = formula.smooth[i];
				if (st.by == var || (st.basis == "re" && st.variable == var) || st.factor == var) factor_role = true;
				auto cov = st.covariates();
				for (intptr_t j = 0; j < cov.size(); j++) other = other || cov[j] == var;
			}
			if (var == formula.response)
			{
				if (family == "binomial") factor_role = true;
				else other = true;
			}
			if (formula.offset == var) other = true;

			if (!factor_role)
			{
				if (!strict) continue;
				if (grouping)
					throw error("reference_levels: '%' is a grouping factor of the random effects; reference levels "
					            "apply to the categorical predictors of a model (and to a binomial response given "
					            "as text)", var);
				if (other)
					throw error("reference_levels: '%' is not a categorical variable of this model (reference "
					            "levels apply to categorical predictors, and to a binomial response given as text)",
					            var);
				throw error("reference_levels: '%' is not a variable of the formula %", var, formula.to_string());
			}

			intptr_t col = find_column(data, var);
			if (col < 0) continue; // reported elsewhere
			if (is_numeric_column(data, col, rows))
			{
				if (!strict) continue;
				throw error("reference_levels: '%' is numeric (every cell is a number), so it is a covariate and has "
				            "no reference level", var);
			}
			bool found = false;
			for (intptr_t r : rows)
			{
				if (data.get_cell(r, col) == level) { found = true; break; }
			}
			if (!found)
			{
				bool in_table = false;
				for (intptr_t r = 0; r < data.row_count() && !in_table; r++)
					in_table = data.get_cell(r, col) == level;
				auto levels = extract_levels(data, col, rows);
				std::string list;
				for (intptr_t k = 0; k < levels.size() && k < 12; k++)
					list += (k ? ", " : "") + std::string(levels[k].data(), (size_t) levels[k].size());
				if (levels.size() > 12) list += ", ...";
				throw error("reference_levels: '%' is not a level of '%' in the rows used by this model%. Its levels "
				            "are: %", level, var,
				            in_table ? " (it occurs only in rows that are left out because a variable of the model "
				                       "is missing there)" : "",
				            String(list.c_str()));
			}
		}
	}

	// ── Contrasts ────────────────────────────────────────────────────
	//
	// The contrasts asked for by name for this fit alone must be those of a
	// factor of the fixed effects or of a random slope: elsewhere they would
	// have no effect. (A single value for all the factors needs no check.)
	if (coding.strict_contrasts)
	{
		for (auto &kv : coding.sum_contrasts)
		{
			const String &var = kv.first;
			bool predictor = false;
			for (intptr_t i = 0; i < formula.fixed.size(); i++)
				predictor = predictor || formula.fixed[i].contains(var);
			for (intptr_t i = 0; i < formula.random.size(); i++)
				for (intptr_t j = 0; j < formula.random[i].slopes.size(); j++)
					predictor = predictor || formula.random[i].slopes[j].contains(var);
			if (!predictor)
			{
				auto vars = formula.all_variables();
				bool present = false;
				for (intptr_t i = 0; i < vars.size(); i++) present = present || vars[i] == var;
				if (present)
					throw error("contrasts: '%' is not a factor of the fixed effects or of a random slope: contrasts do not "
					            "apply to the response, to grouping factors or to the variables of smooth terms", var);
				throw error("contrasts: '%' is not a variable of the formula %", var, formula.to_string());
			}
			intptr_t col = find_column(data, var);
			if (col >= 0 && is_numeric_column(data, col, rows))
				throw error("contrasts: '%' is numeric (every cell is a number), so it is a covariate and has no "
				            "contrasts", var);
		}
	}

	// ── Build design matrix ──────────────────────────────────────────

	auto dm = build_design_matrix(data, formula, rows, family, coding);

	if (dm.nobs <= dm.ncol) {
		throw error("Not enough complete observations (% row%, % parameter%)", dm.nobs, dm.nobs == 1 ? "" : "s", dm.ncol,
		            dm.ncol == 1 ? "" : "s");
	}

	// Rank of the fixed-effects design (before smooth bases are added).
	check_fixed_rank(dm, data, formula, rows, family, coding);

	// The automatic priors of a Bayesian fit, from the parametric design.
	if (resolve) resolve_default_priors(*resolve, dm, formula, family);

	// ── The response must lie in the support of the family ─────────
	//
	// Checked once, here, for every engine (frequentist and Bayesian, with or
	// without random effects or smooths). Audit A1-F4: a binomial response
	// coded 0/1/2 or as proportions, and negative or fractional counts, used
	// to be fitted without a message, some with converged = true.
	//   binomial: 0 or 1 (a text response with two levels is coded 0/1 by
	//             build_design_matrix and passes); proportions and aggregated
	//             counts (successes out of several trials) are not supported;
	//   Poisson, negative binomial: non-negative integers (R only warns for
	//             non-integers; the rule here is stricter on purpose). A value
	//             within 1e-7·max(1, |x|) of an integer (R's relative
	//             tolerance, R_nonint) is taken as that integer;
	//   beta:     strictly between 0 and 1. The data are not altered (audit
	//             A1-F5); responses within 1e-8 of 0 or 1 are allowed, with a
	//             warning added to the fit below, since they dominate it.
	intptr_t beta_near_bound = 0;
	{
		auto num = [](double v) { return String::format("%.15g", v); };
		auto refuse = [&](auto bad, const char *rule, const char *extra) {
			intptr_t count = 0, first = -1;
			for (intptr_t i = 0; i < dm.nobs; i++)
			{
				if (bad(dm.y[i]))
				{
					if (first < 0) first = i;
					count++;
				}
			}
			if (count == 0) return;
			String msg = String::format("The response '%s' of a %s model must be %s: %ld of the %ld observations used "
			                            "%s %s, in row %ld of the data).%s",
			                            formula.response.data(), family == "binomial" ? "binomial"
			                                                    : family == "poisson" ? "Poisson"
			                                                    : family == "negbin" ? "negative binomial" : "beta",
			                            rule, (long) count, (long) dm.nobs,
			                            count == 1 ? "is not (it is" : "are not (the first is", num(dm.y[first]).data(),
			                            (long) (rows[first] + 1), extra);
			throw error(msg);
		};
		if (family == "binomial")
		{
			refuse([](double v) { return v != 0.0 && v != 1.0; }, "0 or 1 (or a text variable with two values)",
			       " Proportions and aggregated counts (numbers of successes out of several trials) are not "
			       "supported: give one row per trial, with a response of 0 or 1.");
		}
		else if (family == "poisson" || family == "negbin")
		{
			refuse([](double v) { return !(v >= 0); }, "a count (a non-negative integer)", "");
			refuse([](double v) { return std::abs(v - std::round(v)) > 1e-7 * std::max(1.0, std::abs(v)); },
			       "a count (a non-negative integer)", "");
			for (intptr_t i = 0; i < dm.nobs; i++) dm.y[i] = std::round(dm.y[i]);
		}
		else if (family == "beta")
		{
			refuse([](double v) { return !(v > 0.0 && v < 1.0); }, "strictly between 0 and 1",
			       " Values of exactly 0 or 1 have no density under the beta distribution; a common remedy is to "
			       "compress the data, (y(n - 1) + 0.5)/n for n observations (Smithson & Verkuilen 2006).");
			for (intptr_t i = 0; i < dm.nobs; i++)
				if (dm.y[i] < 1e-8 || dm.y[i] > 1.0 - 1e-8) beta_near_bound++;
		}
	}

	// ── Extract offset vector (if present) ──────────────────────────

	Array<double> off;
	if (formula.has_offset())
	{
		intptr_t off_col = find_column(data, formula.offset);
		if (off_col < 0) {
			throw error("Offset variable '%' not found in data", formula.offset);
		}
		off = Array<double>(dm.nobs, 0.0);
		for (intptr_t i = 0; i < dm.nobs; i++)
			off[i] = data.get_number(rows[i], off_col);
	}

	// ── Build smooth bases and augment design matrix ──────────────

	intptr_t n_parametric = dm.ncol; // number of purely parametric columns

	// A SmoothSlice represents one block of smooth basis columns in the augmented X.
	// For a plain smooth s(x), there is one slice.
	// For a by-factor smooth s(x, by=f), there is one slice per level of f.
	struct SmoothSlice {
		SmoothBasis basis;       // the shared basis (same knots for all levels)
		intptr_t col_start;      // 0-based starting column in augmented X
		intptr_t col_count;      // number of columns (k_eff)
		intptr_t smooth_index;   // 0-based index into formula.smooth
		String level;            // empty for plain smooth, level name for by-factor
		String difference_from;  // difference smooths: the reference level left out
		bool by_numeric = false; // s(x, by=z) with a numeric z: one block, rows multiplied by z
		String label;            // the term's label (smooth_slice_label)
	};
	std::vector<SmoothSlice> smooth_slices;

	// Difference smooths (see difference_smooth_references): for each smooth
	// term, the level of its by-factor that is left out, or empty.
	const std::vector<String> diff_ref = formula.has_smooth_terms()
	    ? difference_smooth_references(formula, data, rows, coding) : std::vector<String>();

	if (formula.has_smooth_terms())
	{
		// A te() term contains the main effect of each of its variables (and
		// every interaction among them), so another spline smooth of one of
		// them would duplicate part of it and make the fit singular: an s()
		// or te() sharing a variable, or a ti() all of whose variables are in
		// the te(). (A ti() has no main effects, so s(x) + s(z) + ti(x, z) is
		// fine, and so is ti(x, w) alongside te(x, z).) mgcv removes such
		// overlaps (gam.side); Phonometrica does not, so refuse them.
		auto contains = [](const Array<String> &vars, const String &v) {
			for (intptr_t i = 0; i < vars.size(); i++) if (vars[i] == v) return true;
			return false;
		};
		for (intptr_t i = 0; i < formula.smooth.size(); i++)
		{
			for (intptr_t j = 0; j < formula.smooth.size(); j++)
			{
				if (i == j) continue;
				auto &a = formula.smooth[i], &b = formula.smooth[j];
				if (a.basis != "te" || b.basis == "re" || b.basis == "fs" || (b.basis == "te" && j < i)) continue;
				// te(x, z) with its difference smooths te(x, z, by=g).
				if (!diff_ref[(size_t) i].empty() || !diff_ref[(size_t) j].empty()) continue;
				auto ca = a.covariates(), cb = b.covariates();
				if (b.basis == "ti")
				{
					bool inside = true;
					for (intptr_t v = 0; v < cb.size(); v++) inside = inside && contains(ca, cb[v]);
					if (inside) {
						throw error("Smooth terms % and % overlap: % already includes the interaction of its "
						            "variables. Use % alone, or s() main effects with % instead",
						            a.to_string(), b.to_string(), a.to_string(), a.to_string(), b.to_string());
					}
					continue;
				}
				for (intptr_t v = 0; v < cb.size(); v++) {
					if (contains(ca, cb[v])) {
						throw error("Smooth terms % and % both contain '%'. A te() term already includes the "
						            "main effect of each of its variables: remove the other smooth of '%', or "
						            "use ti() for the interaction",
						            a.to_string(), b.to_string(), cb[v], cb[v]);
					}
				}
			}
		}

		for (intptr_t si = 0; si < formula.smooth.size(); si++)
		{
			auto &st = formula.smooth[si];
			intptr_t scol = st.is_tensor() ? -1 : find_column(data, st.variable);

			if (st.basis == "re")
			{
				// ── Random-effect basis ──────────────────────────────
				// Variable must be categorical (grouping factor).
				if (is_numeric_column(data, scol, rows)) {
					throw error("Random-effect smooth s(%, bs=re) requires a categorical variable "
					            "(got numeric)", st.variable);
				}

				auto levels = extract_levels(data, scol, rows,
				                              coding.reference(st.variable));

				// Build per-observation level index (0-based).
				std::vector<intptr_t> indices;
				indices.reserve(rows.size());
				for (intptr_t row : rows)
				{
					auto val = data.get_cell(row, scol);
					for (intptr_t lv = 0; lv < levels.size(); lv++) {
						if (val == levels[lv]) { indices.push_back(lv); break; }
					}
				}

				// For random slopes: extract numeric by-variable values.
				std::vector<double> slope_values;
				if (st.has_by())
				{
					intptr_t by_col = find_column(data, st.by);
					if (!is_numeric_column(data, by_col, rows)) {
						throw error("Random-slope by-variable '%' must be numeric", st.by);
					}
					slope_values.reserve(rows.size());
					for (intptr_t row : rows) {
						slope_values.push_back(data.get_number(row, by_col));
					}
				}

				auto basis = build_re_basis(levels, indices, (intptr_t)rows.size(), slope_values);
				basis.variable = st.variable;

				intptr_t aug_col = n_parametric;
				for (auto &prev : smooth_slices) {
					aug_col += prev.col_count;
				}

				SmoothSlice slice;
				slice.col_start = aug_col;
				slice.col_count = basis.k_eff;
				slice.smooth_index = si;
				slice.basis = std::move(basis);
				smooth_slices.push_back(std::move(slice));
			}
			else if (st.is_factor_smooth())
			{
				// ── Random smooth s(x, g, bs=fs) ─────────────────────
				// mgcv's factor-smooth interaction on the cr basis (see
				// build_fs_basis) or on the thin plate basis with m = 1
				// (build_fs_tp_basis): a curve of x per level of g, built on all
				// the rows; with a by-factor h, one masked copy per level of h
				// (the same basis, penalties and scale, as smoothCon applies the
				// by-variable after the construction), without the reference
				// level for a set of difference smooths.
				if (!is_numeric_column(data, scol, rows)) {
					throw error("Smooth variable '%' must be numeric", st.variable);
				}
				intptr_t gcol = find_column(data, st.factor);
				auto x_vals = extract_numeric(data, scol, rows);
				// Levels in byte order, as mgcv's (no reference level: the
				// levels play symmetric parts).
				auto glevels = extract_levels(data, gcol, rows, String());
				std::map<String, intptr_t> gindex;
				for (intptr_t lv = 0; lv < glevels.size(); lv++) gindex[glevels[lv]] = lv;
				std::vector<intptr_t> idx;
				idx.reserve(rows.size());
				for (intptr_t row : rows) idx.push_back(gindex.at(data.get_cell(row, gcol)));
				if (glevels.size() < 2) {
					throw error("The grouping factor '%' of the random smooth % has a single level in the rows used",
					            st.factor, st.to_string());
				}
				auto basis = st.fs_basis() == "tp" ? build_fs_tp_basis(x_vals, glevels, idx, st.k)
				                                   : build_fs_basis(x_vals, glevels, idx, st.k);
				basis.variable = st.variable;

				auto next_col = [&]() {
					intptr_t c = n_parametric;
					for (auto &prev : smooth_slices) c += prev.col_count;
					return c;
				};
				if (st.has_by())
				{
					intptr_t bcol = find_column(data, st.by);
					if (is_numeric_column(data, bcol, rows)) {
						throw error("A numeric by-variable is not available for random smooths (in %): use a factor, "
						            "which gives one random smooth per level", st.to_string());
					}
					auto levels = extract_levels(data, bcol, rows, coding.reference(st.by));
					std::vector<String> by_vals;
					by_vals.reserve(rows.size());
					for (intptr_t row : rows) by_vals.push_back(data.get_cell(row, bcol));
					const String &omit = diff_ref[(size_t) si];
					for (intptr_t lv = 0; lv < levels.size(); lv++)
					{
						if (!omit.empty() && levels[lv] == omit) continue;
						SmoothSlice slice;
						slice.difference_from = omit;
						slice.basis = basis;
						for (intptr_t i = 0; i < (intptr_t) rows.size(); i++)
						{
							if (by_vals[(size_t) i] == levels[lv]) continue;
							for (intptr_t j = 0; j < basis.k_eff; j++) slice.basis.B(i, j) = 0.0;
						}
						slice.col_start = next_col();
						slice.col_count = basis.k_eff;
						slice.smooth_index = si;
						slice.level = levels[lv];
						smooth_slices.push_back(std::move(slice));
					}
				}
				else
				{
					SmoothSlice slice;
					slice.col_start = next_col();
					slice.col_count = basis.k_eff;
					slice.smooth_index = si;
					slice.basis = std::move(basis);
					smooth_slices.push_back(std::move(slice));
				}
			}
			else
			{
				// ── Spline basis (cr), or tensor product of cr margins (te) ──
				// Find the column(s) and extract numeric values for complete
				// rows, then build the basis (shared knots for all levels).
				SmoothBasis basis;
				if (st.is_tensor())
				{
					std::vector<std::vector<double>> x_vals;
					std::vector<intptr_t> ks;
					for (intptr_t m = 0; m < st.margins.size(); m++)
					{
						intptr_t mcol = find_column(data, st.margins[m]);
						if (mcol < 0) {
							throw error("Smooth variable '%' not found in data", st.margins[m]);
						}
						if (!is_numeric_column(data, mcol, rows)) {
							throw error("Smooth variable '%' must be numeric", st.margins[m]);
						}
						x_vals.push_back(extract_numeric(data, mcol, rows));
						ks.push_back(st.margin_k[m]);
					}
					basis = (st.basis == "ti") ? build_ti_basis(x_vals, ks) : build_te_basis(x_vals, ks);
					basis.variable = st.variable;
					for (intptr_t m = 0; m < st.margins.size(); m++) {
						basis.margins[(size_t) m].variable = st.margins[m];
						basis.margins[(size_t) m].mean = vector_mean(x_vals[(size_t) m]);
					}
				}
				else
				{
					if (!is_numeric_column(data, scol, rows)) {
						throw error("Smooth variable '%' must be numeric", st.variable);
					}
					auto x_vals = extract_numeric(data, scol, rows);
					// A numeric by-variable z that is not constant: the term
					// z·f(x) is not confounded with the intercept, and mgcv's
					// smoothCon drops the sum-to-zero constraint (its test:
					// sd(z) > mean(z)·ε·1000); with a constant z it keeps it.
					bool centred = true;
					if (st.has_by())
					{
						intptr_t bcol = find_column(data, st.by);
						if (is_numeric_column(data, bcol, rows))
						{
							auto z = extract_numeric(data, bcol, rows);
							const double zm = vector_mean(z);
							double ss = 0.0;
							for (double v : z) ss += (v - zm) * (v - zm);
							const double sd = z.size() > 1 ? std::sqrt(ss / double(z.size() - 1)) : 0.0;
							centred = !(sd > zm * std::numeric_limits<double>::epsilon() * 1000.0);
						}
					}
					basis = build_cr_basis(x_vals, st.k, centred);
					basis.mean = vector_mean(x_vals);
				}

				intptr_t by_col = st.has_by() ? find_column(data, st.by) : -1;
				if (st.has_by() && is_numeric_column(data, by_col, rows))
				{
					// Numeric by-variable z: one block, each row of the basis
					// multiplied by z (mgcv's by = z for a numeric z). With z
					// coded 0/1 this is a binary difference smooth: the
					// difference in height and in shape between the rows with
					// z = 1 and the others.
					if (st.is_tensor()) {
						throw error("A numeric by-variable is not available for % terms (in %): use a factor, or s()",
						            st.basis, st.to_string());
					}
					auto z = extract_numeric(data, by_col, rows);
					SmoothSlice slice;
					slice.basis = basis;
					for (intptr_t j = 0; j < basis.k_eff; j++)
						for (intptr_t i = 0; i < (intptr_t) rows.size(); i++)
							slice.basis.B(i, j) = basis.B(i, j) * z[(size_t) i];
					slice.basis.by_mean = vector_mean(z);
					slice.by_numeric = true;
					intptr_t aug_col = n_parametric;
					for (auto &prev : smooth_slices) aug_col += prev.col_count;
					slice.col_start = aug_col;
					slice.col_count = basis.k_eff;
					slice.smooth_index = si;
					smooth_slices.push_back(std::move(slice));
				}
				else if (st.has_by())
				{
					// Factor by-variable: create one masked slice per level.
					intptr_t bcol = by_col;
					auto levels = extract_levels(data, bcol, rows,
					                              coding.reference(st.by));

					// Extract by-variable values for all complete rows.
					std::vector<String> by_vals;
					by_vals.reserve(rows.size());
					for (intptr_t row : rows) {
						by_vals.push_back(data.get_cell(row, bcol));
					}

					const String &omit = diff_ref[(size_t) si];
					for (intptr_t lv = 0; lv < levels.size(); lv++)
					{
						// A difference smooth has no block for the reference level.
						if (!omit.empty() && levels[lv] == omit) continue;
						SmoothSlice slice;
						slice.difference_from = omit;
						// Create a zero-masked copy of the basis for this level.
						slice.basis = basis; // copy (shares knots, F_deriv2, Z_absorb)
						slice.basis.B = Array<double>(dm.nobs, basis.k_eff, 0.0);
						for (intptr_t j = 0; j < basis.k_eff; j++) {
							for (intptr_t i = 0; i < (intptr_t)rows.size(); i++) {
								if (by_vals[i] == levels[lv]) {
									slice.basis.B(i, j) = basis.B(i, j);
								}
								// else: already 0
							}
						}

						intptr_t aug_col = n_parametric;
						for (auto &prev : smooth_slices) {
							aug_col += prev.col_count;
						}
						slice.col_start = aug_col;
						slice.col_count = basis.k_eff;
						slice.smooth_index = si;
						slice.level = levels[lv];
						smooth_slices.push_back(std::move(slice));
					}
				}
				else
				{
					// Plain smooth: one slice.
					intptr_t aug_col = n_parametric;
					for (auto &prev : smooth_slices) {
						aug_col += prev.col_count;
					}

					SmoothSlice slice;
					slice.col_start = aug_col;
					slice.col_count = basis.k_eff;
					slice.smooth_index = si;
					slice.basis = std::move(basis);
					smooth_slices.push_back(std::move(slice));
				}
			}
		}

		// ── scale.penalty (mgcv default scale.penalty=TRUE) ──────────
		//
		// Multiply each penalty S[m] of each slice by the factor the basis
		// constructor computed the way mgcv's smoothCon() does:
		// ‖B_raw‖∞² / ‖S_raw[m]‖₁, on the raw full-data basis. log10(λ) is
		// then on the same scale as mgcv's log10(m$sp). By-factor slices are
		// copies of one basis and so share the factors, as in mgcv (the scale
		// is fixed before the by-split). Random-effect smooths (bs="re") keep
		// S_scale = 1: mgcv computes the factor for them too, but on the basis
		// before the by-variable is applied, where it equals 1 (indicator
		// columns, identity penalty), so that S.scale is 1 for "re" terms.
		for (auto &sl : smooth_slices)
		{
			auto &sb = sl.basis;
			if (sb.type == "re") continue;
			for (size_t m = 0; m < sb.S.size(); m++)
			{
				double scale = (m < sb.S_scale.size()) ? sb.S_scale[m] : 1.0;
				if (scale == 1.0) continue;
				auto &Sm = sb.S[m];
				for (intptr_t i = 0; i < Sm.nrow(); i++) {
					for (intptr_t j = 0; j < Sm.ncol(); j++) {
						Sm(i, j) *= scale;
					}
				}
			}
		}

		// ── Aliased smooths (audit A4-F1) ────────────────────────────
		//
		// The straight line in x is in the null space of the penalty of s(x)
		// (and of te(x, z), and summed over the levels, of s(x, by=g)), so the
		// formula is not identifiable when another term contains it too: the
		// penalised normal equations are singular whenever the search drives
		// the smoothing parameters up, and the fit returned meaningless numbers
		// (EDF of 1e14, "converged"). mgcv fits some of these designs by
		// dropping columns; Phonometrica refuses them before the search, with
		// a message that says what to write. First the common cases, by name;
		// then a rank test of the unpenalised part of the design, after the
		// difference smooths have been made (they are what makes
		// g + s(x) + s(x, by=g) identifiable).
		for (auto &sl : smooth_slices)
			sl.label = smooth_slice_label(formula.smooth[sl.smooth_index], sl.level, sl.difference_from);
		{
			// A numeric main effect that a spline smooth already contains.
			for (intptr_t t = 0; t < formula.fixed.size(); t++)
			{
				auto &ft = formula.fixed[t];
				if (ft.is_interaction()) continue;
				const String &v = ft.variables[0];
				intptr_t vcol = find_column(data, v);
				if (vcol < 0 || !is_numeric_column(data, vcol, rows)) continue;
				for (intptr_t i = 0; i < formula.smooth.size(); i++)
				{
					auto &st = formula.smooth[i];
					// A random smooth has no unpenalised part (its straight lines are
					// shrunk by its own ridges), so x + s(x, g, bs=fs) is identified.
					if (st.basis == "re" || st.basis == "ti" || st.basis == "fs") continue;
					// z·f(x) with a numeric z does not contain the straight line in x.
					if (st.has_by() && is_numeric_column(data, find_column(data, st.by), rows)) continue;
					auto cov = st.covariates();
					bool has = false;
					for (intptr_t c = 0; c < cov.size(); c++) has = has || cov[c] == v;
					if (!has) continue;
					throw error("The term '%' and the smooth term % are aliased: '%' is already part of %, because a "
					            "smooth contains the straight line in its variable. Remove '%' from the formula (the "
					            "linear trend is estimated within the smooth)",
					            v, st.to_string(), v, st.to_string(), v);
				}
			}
			// Numeric by-variables (z·f(x), not centred): z is part of the
			// term (z times a constant, the difference in height), so z cannot
			// be a parametric term too, nor the by-variable of a second such
			// smooth (Wieling 2018: the binary predictor is not included as a
			// fixed effect, and each binary predictor occurs only once).
			for (size_t a = 0; a < smooth_slices.size(); a++)
			{
				auto &sa = smooth_slices[a];
				if (!sa.by_numeric || sa.basis.k_eff != sa.basis.k) continue;   // centred: z constant
				auto &st = formula.smooth[sa.smooth_index];
				for (intptr_t t = 0; t < formula.fixed.size(); t++)
				{
					if (formula.fixed[t].is_interaction() || formula.fixed[t].variables[0] != st.by) continue;
					throw error("The term '%' and the smooth term % are aliased: a smooth with a numeric by-variable is "
					            "not centered, so it already contains '%' times a constant (for a 0/1 variable, the "
					            "difference in height between the two groups). Remove '%' from the formula",
					            st.by, st.to_string(), st.by, st.by);
				}
				for (size_t b2 = a + 1; b2 < smooth_slices.size(); b2++)
				{
					auto &sb = smooth_slices[b2];
					if (!sb.by_numeric || sb.basis.k_eff != sb.basis.k) continue;
					auto &st2 = formula.smooth[sb.smooth_index];
					if (st2.by != st.by) continue;
					throw error("The smooth terms % and % are aliased: both contain '%' times a constant, since a smooth "
					            "with a numeric by-variable is not centered. A numeric by-variable can be used in only "
					            "one smooth term: keep one of them, or make '%' a factor and use difference smooths",
					            st.to_string(), st2.to_string(), st.by, st.by);
				}
			}

			// The rank test: the parametric columns together with each block's
			// basis restricted to the null space of its penalty (the
			// eigenvectors of S with an eigenvalue below 1e-10 times the
			// largest, as make_penalty_set), columns scaled to unit length and
			// tested as the fixed-effects design is (R's rule, tolerance 1e-7).
			// The parametric part has already passed that test, so an aliased
			// column belongs to a smooth.
			std::vector<intptr_t> owner;   // per column of X0: -1 parametric, else the slice
			std::vector<Eigen::VectorXd> cols;
			Eigen::Map<const Eigen::MatrixXd> Xp(dm.X.data(), dm.nobs, n_parametric);
			for (intptr_t j = 0; j < n_parametric; j++) { cols.push_back(Xp.col(j)); owner.push_back(-1); }
			for (size_t k = 0; k < smooth_slices.size(); k++)
			{
				auto &sb = smooth_slices[k].basis;
				const intptr_t kc = smooth_slices[k].col_count;
				if (kc == 0 || sb.S.empty()) continue;
				Eigen::MatrixXd S_sum = Eigen::MatrixXd::Zero(kc, kc);
				for (auto &Sm : sb.S) S_sum += Eigen::Map<const Eigen::MatrixXd>(Sm.data(), kc, kc);
				Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(0.5 * (S_sum + S_sum.transpose()));
				const auto &ev = es.eigenvalues();
				const double tol = std::max(ev.maxCoeff(), 0.0) * 1e-10;
				Eigen::Map<const Eigen::MatrixXd> Bk(sb.B.data(), dm.nobs, kc);
				for (intptr_t e = 0; e < kc; e++)
				{
					if (ev[e] > tol) continue;
					cols.push_back(Bk * es.eigenvectors().col(e));
					owner.push_back((intptr_t) k);
				}
			}
			Eigen::MatrixXd X0(dm.nobs, (intptr_t) cols.size());
			for (size_t j = 0; j < cols.size(); j++) X0.col((intptr_t) j) = cols[j];
			auto rr = design_rank(X0);
			if (!rr.aliased.empty())
			{
				auto name_of = [&](intptr_t j) -> std::string {
					return owner[(size_t) j] < 0 ? "'" + str_of(dm.coef_names[j]) + "'"
					                             : str_of(smooth_slices[(size_t) owner[(size_t) j]].label);
				};
				const intptr_t j0 = rr.aliased[0];
				std::vector<std::string> others;
				for (auto &c : rr.combination[0])
				{
					if (std::abs(c.second) < 1e-10) continue;
					std::string nm = name_of(c.first);
					if (nm != name_of(j0) && std::find(others.begin(), others.end(), nm) == others.end())
						others.push_back(nm);
				}
				std::string with;
				for (size_t k = 0; k < others.size(); k++)
				{
					if (k) with += (k + 1 == others.size()) ? " and " : ", ";
					with += others[k];
				}
				std::string msg = "The smooth term " + name_of(j0) + " is aliased" +
				                  (with.empty() ? std::string(" with itself") : " with " + with) +
				                  ": the part of " + name_of(j0) + " that its penalty leaves free (a straight line, or a "
				                  "constant) is a combination of those terms, so the model cannot be estimated. Remove "
				                  "one of these terms, or the predictor they share from the parametric part";
				throw error(String(msg.data(), (intptr_t) msg.size()));
			}
		}

		// Total augmented dimension.
		intptr_t p_total = n_parametric;
		for (auto &sl : smooth_slices) {
			p_total += sl.col_count;
		}

		// Build augmented X: [X_parametric | B_1 | B_2 | ...]
		Array<double> X_aug(dm.nobs, p_total, 0.0);

		// Copy parametric columns.
		for (intptr_t j = 0; j < n_parametric; j++) {
			for (intptr_t i = 0; i < dm.nobs; i++) {
				X_aug(i, j) = dm.X(i, j);
			}
		}

		// Copy smooth basis columns.
		for (auto &sl : smooth_slices)
		{
			for (intptr_t j = 0; j < sl.col_count; j++) {
				for (intptr_t i = 0; i < dm.nobs; i++) {
					X_aug(i, sl.col_start + j) = sl.basis.B(i, j);
				}
			}
		}

		// Update coefficient names.
		Array<String> aug_names;
		for (intptr_t j = 0; j < dm.coef_names.size(); j++) {
			aug_names.append(dm.coef_names[j]);
		}
		for (auto &sl : smooth_slices)
		{
			auto &st = formula.smooth[sl.smooth_index];
			for (intptr_t j = 0; j < sl.col_count; j++)
			{
				// s(x).1, s(x):a.1 for the slice of level a of an ordinary
				// by-factor smooth; a difference smooth's and a numeric-by
				// smooth's are spelled as their label, s(x):g[b-a].1, s(x):z.1.
				String name;
				if (st.is_factor_smooth())
				{
					// mgcv's s(x,g).1, with :h[a] or :h[b-a] for a by-level.
					name = "s(";
					name.append(st.variable);
					name.append(",");
					name.append(st.factor);
					name.append(")");
					if (!sl.level.empty())
					{
						name.append(":");
						name.append(st.by);
						name.append("[");
						name.append(sl.level);
						if (!sl.difference_from.empty()) { name.append("-"); name.append(sl.difference_from); }
						name.append("]");
					}
				}
				else if (!sl.difference_from.empty() || sl.by_numeric)
					name = sl.label;   // s(x):g[b-a].1, s(x):z.1 (mgcv's name for a numeric by)
				else
				{
					name = st.head();
					name.append(st.variable);
					name.append(")");
					if (!sl.level.empty()) {
						name.append(":");
						name.append(sl.level);
					}
				}
				name.append(".");
				name.append(std::to_string(j + 1));
				aug_names.append(std::move(name));
			}
		}

		// Replace dm fields with augmented versions.
		dm.X = std::move(X_aug);
		dm.ncol = p_total;
		dm.coef_names = std::move(aug_names);
	}

	// ── A constant response (audit A2-F7) ───────────────────────────
	// A binomial response with a single outcome, or counts that are all 0, have
	// no finite maximum-likelihood estimate whatever the predictors: the
	// intercept goes to ±∞. Frequentist fixed-effects models stop here with an
	// error that says so (they used to return an intercept of ±35 and no message).
	// The test concerns the response only, so it applies to GAMs too (audit
	// A4-F3: binomial and Poisson GAMs with such responses were returned as
	// converged, with coefficients of ±25 and standard errors in the
	// thousands). A Gaussian or Student-t GAM whose response is constant has
	// no variation to estimate its scale and smoothing parameters from, and
	// is refused as well.
	if (!priors && !formula.has_random_effects() && dm.y.size() > 0)
	{
		const intptr_t ny = dm.y.size();
		bool constant = true;
		for (intptr_t i = 1; i < ny && constant; i++) constant = dm.y[i] == dm.y[0];
		if (formula.has_smooth_terms() && (family == "gaussian" || family == "student") && constant)
		{
			throw error("The response '%' is constant (every one of the % observations used is %): a % model with "
			            "smooth terms has no variation left to estimate its smoothing parameters and its scale from",
			            formula.response, ny, String::format("%g", dm.y[0]),
			            family == "gaussian" ? "Gaussian" : "Student-t");
		}
		if (family == "binomial" && constant)
		{
			String value = dm.response_levels.size() == 2 ? dm.response_levels[dm.y[0] == 1 ? 1 : 0]
			                                              : String::format("%g", dm.y[0]);
			throw error("The response '%' is constant (every one of the % observations used is %): a binomial model "
			            "needs both outcomes; its intercept would be infinite", formula.response, ny, value);
		}
		if ((family == "poisson" || family == "negbin") && constant && dm.y[0] == 0)
		{
			throw error("The response '%' is 0 in every one of the % observations used: a % model cannot be fitted "
			            "(its intercept would be minus infinity)", formula.response, ny,
			            family == "poisson" ? "Poisson" : "negative binomial");
		}
	}

	// ── Fit the model ────────────────────────────────────────────────

	Model model;

	// Track whether the chosen fitting path went through mixed_model_multistart.
	// mixed_model() handles the REML→ML coercion warning itself for paths it
	// owns; the fallback warning block after the if-chain covers only the
	// remaining engines (lm, glm, penalized_*) which have no FitOptions
	// awareness.
	bool went_through_mixed_model = false;

	// Quadrature of the likelihood ("quadrature"): the models that never reach
	// the engine of the mixed models, which makes the other checks
	// (LikelihoodQuadrature in mixed_model.cpp).
	if (opts && opts->quadrature > 1 && (formula.has_smooth_terms() || !formula.has_random_effects()))
		throw error("Quadrature of the likelihood (\"quadrature\") is available for models with one random term that "
		            "has a single effect per group, such as (1 | Speaker), as in lme4");
	if (formula.has_smooth_terms() && formula.has_random_effects())
	{
		throw error("Models with both smooth terms and (1|group) random effects are not yet supported. "
		            "To account for grouping structure in a GAM, use s(group, bs=re) instead of (1|group). "
		            "For example: F1 ~ vowel + s(duration) + s(speaker, bs=re)");
	}

	if (formula.has_smooth_terms())
	{
		// ── GAM path: penalized regression with GCV ──────────────
		// Build smooth column range descriptors, with their (rescaled) penalties.
		std::vector<SmoothColumnRange> ranges;
		for (auto &sl : smooth_slices)
		{
			auto &st = formula.smooth[sl.smooth_index];
			SmoothColumnRange scr;
			scr.col_start = sl.col_start;
			scr.col_count = sl.col_count;
			scr.variable = st.variable;
			scr.by = st.by;
			if (!sl.level.empty()) {
				// Label: "F1:speaker_level" for by-factor
				scr.variable.append(":");
				scr.variable.append(sl.level);
			}
			scr.basis = st.basis;
			scr.factor = st.factor;
			scr.levels = sl.basis.levels;
			scr.label = sl.label;
			scr.difference_from = sl.difference_from;
			scr.by_numeric = sl.by_numeric;
			scr.k = st.is_tensor() ? sl.basis.k : st.k;   // te(), ti(): Π k_i
			scr.penalties = sl.basis.S;
			for (intptr_t m = 0; m < st.margins.size(); m++) scr.margins.push_back(st.margins[m]);
			ranges.push_back(std::move(scr));
		}

		// Smoothing-parameter selection (audit A4-F4): REML by default
		// (Laplace REML for the families other than the Gaussian), as mgcv's
		// method = "REML"; ML on request (fit_method = "ML"), as mgcv's
		// method = "ML" (Laplace ML for the other families); GCV (Gaussian) /
		// UBRE (Poisson, binomial) on request
		// (fit_method = "GCV"), as mgcv's method = "GCV.Cp", which is mgcv's
		// own default. Negative binomial, beta and Student t use REML when
		// GCV is asked, with θ / φ / σ, ν estimated jointly: this is noted.
		// A Bayesian fit ignores the criterion.
		const bool gcv_asked = opts && opts->method == Method::GCV;
		const Method gam_method = gcv_asked ? Method::GCV
		                          : ((opts && opts->method == Method::ML && !priors) ? Method::ML : Method::REML);
		if (family == "gaussian")
		{
			double rho = ar ? ar->rho : 0.0;
			if (ar && ar->estimate)
				rho = profile_ar_rho(dm.y, dm.X, n_parametric, ranges, off, ar_starts, progress, gam_method);
			model = penalized_lm(dm.y, dm.X, n_parametric, ranges, progress, off, gam_method, rho, ar_starts,
			                     priors, &dm.coef_names);
			if (ar)
			{
				model.ar = *ar;
				model.ar.rho = rho;
				model.ar.table_series = use_table_series;
				model.ar_starts = ar_starts;
				model.ar_series_values = ar_series_values;
				model.compute_ar_residuals();
				if (!ar_first_broken_series.empty())
				{
					String msg = String::format("The rows of series '%s' are not contiguous (%d runs for %d distinct "
					                            "values of '%s'): sort the data by series and time, or give a time "
					                            "column.", ar_first_broken_series.data(), (int) ar_starts.size(),
					                            (int) ar_series_values, ar->series.data());
					if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
					model.fit_warning.append(msg);
				}
				if (ar_gap_series > 0)
				{
					String msg = String::format("Gaps in '%s' in %d of the %d series (a step of up to %.3g times the usual step "
					                            "of the series). The measurements on either side of a gap are treated as "
					                            "consecutive, and the standard errors and p-values may then be inaccurate.",
					                            ar->time.data(), (int) ar_gap_series, (int) ar_timed_series, ar_largest_gap);
					if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
					model.fit_warning.append(msg);
				}
				if (ar_tied_series > 0)
				{
					String msg = String::format("Several rows with the same value of '%s' in %d of the %d series: check that "
					                            "'%s' identifies each trajectory.", ar->time.data(), (int) ar_tied_series,
					                            (int) ar_timed_series, ar->series.data());
					if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
					model.fit_warning.append(msg);
				}
				// An estimated ρ is one more parameter in AIC and BIC (audit
				// A4-F9; nlme's gamm counts the parameter of corAR1 so); a ρ
				// given by the user is not estimated and is not counted (mgcv's
				// bam(rho = ...)).
				if (ar->estimate && !priors)
				{
					model.aic += 2.0;
					model.bic += std::log((double) model.nobs);
				}
			}
		}
		else
		{
			auto fam = Family::from_name(family);
			model = penalized_glm(dm.y, dm.X, fam, n_parametric, ranges, progress, max_iter, off, gam_method,
			                      priors, &dm.coef_names);
			if (gcv_asked && !priors && (family == "negbin" || family == "beta" || family == "student"))
			{
				const char *extra = family == "negbin" ? "theta" : (family == "beta" ? "phi" : "sigma and nu");
				String msg = String::format("GCV/UBRE is not available for the %s family: the smoothing parameters were "
				                            "selected by REML, which also estimates %s (as mgcv does for this family).",
				                            family == "negbin" ? "negative binomial" : family.data(), extra);
				if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
				model.fit_warning.append(msg);
			}
		}

		// What compare() needs to refit the model by ML (Model::gam_refit).
		if (!priors)
		{
			auto refit = std::make_shared<GamRefit>();
			refit->ranges = ranges;
			refit->n_parametric = n_parametric;
			model.gam_refit = std::move(refit);
		}

		// Random terms without Satterthwaite's degrees of freedom (audit
		// A4-F12). A Gaussian GAM fitted by REML gives the parametric terms
		// Satterthwaite's df (penalized_lm). A GCV fit, or a family other than
		// the Gaussian, refers them to t on n − EDF or to the standard normal,
		// which is liberal for a term that varies between the levels of a
		// grouping factor with few levels: a note when the fewest levels of a
		// random term's factor are below 30 (the summary always names the
		// reference distribution). well_identified is not touched.
		if (!priors)
		{
			const bool satt = family == "gaussian" && model.method == Method::REML;
			intptr_t fewest = 0;
			String fewest_term, fewest_factor;
			for (auto &sr : ranges)
			{
				if (sr.basis != "re" && sr.basis != "fs") continue;
				intptr_t levels = 0;
				if (sr.basis == "re") levels = sr.col_count;
				else if (sr.k > 0 && sr.col_count % sr.k == 0) levels = sr.col_count / sr.k;
				if (levels > 0 && (fewest == 0 || levels < fewest))
				{
					fewest = levels;
					fewest_term = sr.label;
					fewest_factor = sr.basis == "re" ? sr.variable : sr.factor;
				}
			}
			if (!satt && fewest > 0 && fewest < 30)
			{
				String reference = family == "gaussian" ? String("Student's t on n - EDF degrees of freedom")
				                                        : String("the standard normal (Wald z)");
				String why = family == "gaussian"
				    ? String::format("the smoothing parameters were selected by %s",
				                     model.method == Method::ML ? "ML" : "GCV")
				    : String::format("the %s family has no such correction", family.data());
				String todo = family == "gaussian"
				    ? String("Fit the model by REML (the default), which gives these terms Satterthwaite's degrees of "
				             "freedom.")
				    : String("Interpret these tests and intervals with care (mixed models of this family use the same "
				             "reference).");
				String msg = String::format(
					"The grouping factor '%s' of the random term %s has %ld levels, and the tests and intervals of the "
					"parametric terms are referred to %s (%s, so no Satterthwaite degrees of freedom are computed): for a "
					"term that varies between the levels of '%s' (a condition between speakers, for example) they are "
					"liberal when the factor has few levels (in simulations, about 11 %% rejections of a true null at "
					"the 5 %% level with 6 levels, 6.4 %% with 16). %s", fewest_factor.data(), fewest_term.data(),
					(long) fewest, reference.data(), why.data(), fewest_factor.data(), todo.data());
				if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
				model.fit_warning.append(msg);
			}
		}

		// Persist per-smooth basis state on the returned model so predict()
		// can replay the basis at new x-values after a save/load round trip.
		// smooth_slices and model.smooth_terms are populated in the same
		// formula order (one slice per by-level for by-factor smooths, one
		// per smooth otherwise), so a simple parallel walk is correct.
		// We deliberately drop the n × k_eff training basis B and the
		// k_eff × k_eff penalty S — neither is consulted by SmoothBasis::predict,
		// and keeping them would bloat .phon-analysis files for no gain.
		if (smooth_slices.size() == (size_t) model.smooth_terms.size())
		{
			for (intptr_t i = 0; i < (intptr_t) smooth_slices.size(); i++)
			{
				SmoothBasis &sb = smooth_slices[i].basis;
				sb.B = Array<double>();   // training-only, drop for storage
				sb.S.clear();             // penalties, not needed at predict
				model.smooth_terms[i].basis_data = std::move(sb);
				model.smooth_terms[i].difference_from = smooth_slices[i].difference_from;
				model.smooth_terms[i].by_numeric = smooth_slices[i].by_numeric;
				model.smooth_terms[i].factor = formula.smooth[smooth_slices[i].smooth_index].factor;
			}
		}
	}
	else if (formula.has_random_effects())
	{
		// ── Mixed model path (unified Laplace engine) ────────────────
		std::vector<GroupingInfo> groups;
		for (intptr_t i = 0; i < formula.random.size(); i++)
		{
			groups.push_back(build_grouping(data, formula.random[i], rows, coding));
		}
		check_random_terms(formula, groups);
		auto fam = Family::from_name(family);

		// Multi-start activates by default for Student-t (n_starts = 4);
		// other families fall through to a single fit. See the wrapper
		// in mixed_model.cpp for the perturbation strategy.
		FitOptions effective_opts = opts ? *opts : FitOptions{};
		// Default method: REML for a frequentist Gaussian mixed model (audit
		// A3a-F4), ML otherwise. An explicit choice is kept as it is.
		if (!effective_opts.method)
			effective_opts.method = (family == "gaussian" && !priors) ? Method::REML : Method::ML;
		if (resolve) resolve_random_effect_priors(*resolve, groups);
		// A Bayesian fit that is likely to take long says so before it starts
		// (fix batch 30), to the hook of the caller, which may cancel it; so
		// does one whose priors do not suit the origin of a predictor.
		if (priors && fit_notice_hook)
		{
			String notice = bayesian_cost_notice(family, groups, dm.nobs);
			const String at_zero = user_priors_at_zero_warning(groups, *priors, dm.nobs, true);
			if (!notice.empty() && !at_zero.empty()) notice.append(String(" "));
			notice.append(at_zero);
			if (!notice.empty() && !fit_notice_hook(notice)) throw FitCancelled();
		}
		model = with_offset_hint(formula, family, off, [&] {
			return mixed_model_multistart(dm.y, dm.X, groups, fam, progress, priors, &dm.coef_names, max_iter, off,
			                              effective_opts);
		});
		went_through_mixed_model = true;
		if (priors)
		{
			for (const String &w : {bayesian_range_warning(formula, groups, model.family),
			                        user_priors_at_zero_warning(groups, *priors, dm.nobs, false)})
			{
				if (w.empty()) continue;
				if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
				model.fit_warning.append(w);
			}
		}
	}
	else if (family == "gaussian")
	{
		model = lm(dm.y, dm.X, off);
	}
	else if (family == "negbin" || family == "beta" || family == "student")
	{
		// Route through the Laplace engine with empty groups for unified
		// optimization, ensuring comparable log-likelihoods with mixed models.
		std::vector<GroupingInfo> groups;
		auto fam = Family::from_name(family);
		FitOptions effective_opts = opts ? *opts : FitOptions{};
		model = with_offset_hint(formula, family, off, [&] {
			return mixed_model_multistart(dm.y, dm.X, groups, fam, progress, priors, &dm.coef_names, max_iter, off,
			                              effective_opts);
		});
		went_through_mixed_model = true;
	}
	else
	{
		auto fam = Family::from_name(family);
		model = glm(dm.y, dm.X, fam, false, max_iter, off);
	}

	// The offset at the rows used, and its mean: the value of the offset in
	// the reference grid of marginal means and effect plots (audit A7-F3),
	// as emmeans holds it by default. Every engine adds the offset to η.
	if (formula.has_offset() && off.size() == dm.nobs && dm.nobs > 0)
	{
		if (model.offset.empty()) model.offset = off;
		double sum = 0.0;
		for (intptr_t i = 0; i < off.size(); i++) sum += off[i];
		model.offset_mean = sum / double(off.size());
	}

	// ── REML-coercion warning for non-LMM paths that bypass mixed_model() ──
	//
	// mixed_model() already records this warning when REML is requested
	// for a non-Gaussian or no-RE Laplace path. But fit_impl branches to
	// lm()/glm()/penalized_*() for paths that never enter mixed_model(),
	// and those engines have no awareness of FitOptions. We surface the
	// warning here so users get consistent feedback regardless of which
	// underlying engine handles their fit. The went_through_mixed_model
	// guard prevents a double-warning on the (negbin|beta|student)+no-RE
	// path, which routes through mixed_model_multistart() with empty
	// groups and is handled by mixed_model()'s own coercion logic.
	// GAMs honour REML themselves (smoothing-parameter selection), so they
	// are exempt.
	if (gcv_ignored)
	{
		String warn = String::format("GCV selects the smoothing parameters of GAMs, and this model has no smooth term "
		                             "(s(), te(), ti()): it was fitted by its default method (%s).",
		                             model.fit_method_name());
		if (!model.fit_warning.empty()) warn.append(String("\n") + model.fit_warning);
		model.fit_warning = std::move(warn);
	}
	if (opts && opts->method == Method::REML && !went_through_mixed_model && model.smooth_terms.empty())
	{
		String reason;
		if (model.family != "gaussian")
			reason = "REML applies to Gaussian models only";
		else
			reason = "REML applies to mixed-effects models only (no random effects in formula)";

		String warn = String::format(
			"REML requested but fit used ML: %s.", reason.data());
		if (!model.fit_warning.empty()) {
			warn.append(String("\n"));
			warn.append(model.fit_warning);
			model.fit_warning = std::move(warn);
		} else {
			model.fit_warning = std::move(warn);
		}
	}

	// ── Residual and null deviance, separation (fixed-effects models) ──
	//
	// Audit A2-F9: R's deviance() and null.deviance, for the families that
	// have them (Gaussian, binomial, Poisson, negative binomial at θ̂); NaN
	// for beta and Student t. Audit A2-F7: separated data (binomial) and
	// counts that are all 0 where some coefficients act alone, diagnosed on
	// the fitted values and the design, whichever engine fitted the model
	// (IRLS for binomial and Poisson, the Laplace engine with no random
	// effect for the negative binomial).
	if (!priors && !model.is_bayesian() && !model.has_random_effects() && model.smooth_terms.empty()
	    && model.fitted.size() == dm.y.size())
	{
		Family fam_d = family == "negbin" ? Family::negbin(model.theta)
		             : family == "gaussian" ? Family::gaussian() : Family::from_name(family);
		// Bernoulli: the saturated log-likelihood is 0, so the residual deviance
		// is −2ℓ, which the engine computes from η, accurately for every η
		// (audit A1-F7); from the fitted probabilities it could not be where
		// 1 − μ is not representable.
		model.residual_deviance = family == "binomial" ? -2.0 * model.loglik
		                                               : residual_deviance(dm.y, model.fitted, fam_d);
		model.null_deviance = null_deviance(dm.y, off, fam_d, formula.intercept);
		model.df_null = std::isnan(model.null_deviance) ? 0 : model.nobs - (formula.intercept ? 1 : 0);

		intptr_t n_boundary = 0;
		auto sep = separated_coefficients(dm.y, dm.X, model.fitted, family, &n_boundary);
		if (!sep.empty())
		{
			std::string names;
			for (size_t k = 0; k < sep.size(); k++)
			{
				if (k) names += (k + 1 == sep.size()) ? " and " : ", ";
				const intptr_t j = sep[k];
				names += j < dm.coef_names.size() ? std::string(dm.coef_names[j].data()) : "#" + std::to_string(j + 1);
			}
			const bool all = (intptr_t) sep.size() == dm.X.ncol();
			const bool plural = sep.size() > 1;
			const std::string these = n_boundary == 1 ? "this observation" : "these observations";
			std::string msg;
			if (family == "binomial")
				msg = "the data are separated: the fitted probability of " + std::to_string(n_boundary)
				      + (n_boundary == 1 ? " observation is numerically 0 or 1, equal to its response"
				                         : " observations is numerically 0 or 1, equal to their response");
			else
				msg = "the response is 0 in every observation of a part of the data that some coefficients describe on "
				      "their own (the analogue of separation for counts): the fitted count of "
				      + std::to_string(n_boundary) + (n_boundary == 1 ? " observation" : " observations") + " is numerically 0";
			if (resolve)
			{
				// A Bayesian fit (bayesian_adjust): the posterior is proper and
				// its mode finite, but on the side where the likelihood keeps
				// increasing it rests on the prior alone, and it is skewed
				// (audit A5a-F6).
				msg = (family == "binomial" ? std::string("The data are separated") : std::string("The response is 0 in a part of the data that some coefficients describe on their own"))
				      + ": for " + names + ", the posterior rests on the prior on one side and is skewed, so its "
				      "normal approximation is rough";
			}
			else if (all)
				msg += "; none of the coefficients (" + names + ") can be estimated: the likelihood keeps increasing "
				       "as they go to infinity, so the estimates, standard errors and tests are meaningless";
			else if (plural)
				msg += "; the coefficients " + names + " cannot be estimated: the likelihood keeps increasing as they "
				       "go to infinity, so their estimates, standard errors and tests are meaningless. The other "
				       "coefficients are valid: they are those of the fit without " + these;
			else
				msg += "; the coefficient " + names + " cannot be estimated: the likelihood keeps increasing as it "
				       "goes to infinity, so its estimate, standard error and test are meaningless. The other "
				       "coefficients are valid: they are those of the fit without " + these;
			msg += ".";
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(String(msg.data(), (intptr_t) msg.size()));
			model.well_identified = false;
		}
	}

	// ── A beta model beyond the bounds of its mean ──────────────────
	// The likelihood of the beta family and its derivatives are evaluated at a
	// mean kept in [1e-10, 1 − 1e-10] (family.hpp), beyond which they no longer
	// depend on η: a fit with rows there is not that of the model. It takes an
	// offset at odds with the response.
	if (family == "beta")
	{
		intptr_t beyond = 0;
		for (intptr_t i = 0; i < model.fitted.size(); i++)
			if (model.fitted[i] <= 1e-10 || model.fitted[i] >= 1.0 - 1e-10) beyond++;
		if (beyond > 0)
		{
			String msg = String::format("The fitted mean of %ld observation%s is closer to 0 or 1 than the beta family can be "
			                            "evaluated: the estimates, standard errors and intervals are unreliable. Check the "
			                            "scale of the predictors and of the offset, if there is one.", (long) beyond,
			                            beyond == 1 ? "" : "s");
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(msg);
		}
	}

	// ── Separation in a GAM (audit A4-F3) ───────────────────────────
	// The rule of the fixed-effects models, on the fitted values of the
	// penalized fit and the whole design (parametric and basis columns): a
	// binary response that the predictors separate, or counts that are all 0
	// in a part of the data some coefficients describe alone, give a P-IRLS
	// fit with the linear predictor at ±25 or beyond and standard errors in
	// the thousands, which used to be returned as an ordinary converged fit.
	// The message names terms rather than basis coefficients.
	if (!priors && !model.is_bayesian() && !model.smooth_terms.empty() && model.fitted.size() == dm.y.size()
	    && (family == "binomial" || family == "poisson" || family == "negbin"))
	{
		intptr_t n_boundary = 0;
		auto sep = separated_coefficients(dm.y, dm.X, model.fitted, family, &n_boundary);
		if (!sep.empty())
		{
			std::vector<std::string> terms;
			for (intptr_t j : sep)
			{
				std::string nm;
				if (j < n_parametric) nm = j < dm.coef_names.size() ? str_of(dm.coef_names[j]) : "#" + std::to_string(j + 1);
				for (auto &sl : smooth_slices)
					if (j >= sl.col_start && j < sl.col_start + sl.col_count) nm = str_of(sl.label);
				if (std::find(terms.begin(), terms.end(), nm) == terms.end()) terms.push_back(nm);
			}
			std::string names;
			for (size_t k = 0; k < terms.size(); k++)
			{
				if (k) names += (k + 1 == terms.size()) ? " and " : ", ";
				names += terms[k];
			}
			const bool all = (intptr_t) sep.size() == dm.X.ncol();
			std::string msg;
			if (family == "binomial")
				msg = "the data are separated: the fitted probability of " + std::to_string(n_boundary)
				      + (n_boundary == 1 ? " observation is numerically 0 or 1, equal to its response"
				                         : " observations is numerically 0 or 1, equal to their response");
			else
				msg = "the response is 0 in every observation of a part of the data that some terms describe on their "
				      "own (the analogue of separation for counts): the fitted count of "
				      + std::to_string(n_boundary) + (n_boundary == 1 ? " observation" : " observations") + " is numerically 0";
			if (all)
				msg += "; none of the terms (" + names + ") can be estimated: the likelihood keeps increasing as their "
				       "coefficients go to infinity, so the estimates, standard errors and tests are meaningless.";
			else
				msg += "; the term" + std::string(terms.size() > 1 ? "s " : " ") + names + (terms.size() > 1 ? " cannot" : " cannot") +
				       " be estimated: the likelihood keeps increasing as some of their coefficients go to infinity, so "
				       "their estimates, standard errors and tests are meaningless, and those of the other terms "
				       "should not be trusted either.";
			// On separated data the smoothing criterion can keep decreasing as a
			// smoothing parameter goes to its lower bound (the fit chases the
			// infinite coefficients), and the smoothing parameter means nothing:
			// the warning that the search stopped on the lower bound
			// (check_lambda_bounds) is dropped, so that the separation message
			// stands alone (and first).
			{
				std::string kept, w = str_of(model.fit_warning);
				size_t pos = 0;
				while (pos <= w.size())
				{
					size_t nl = w.find('\n', pos);
					std::string line = w.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
					const bool lower_bound = line.rfind("The smoothing parameter", 0) == 0
					                         && line.find("stopped on the lower bound of the search") != std::string::npos;
					if (!lower_bound && !line.empty()) kept += (kept.empty() ? "" : "\n") + line;
					if (nl == std::string::npos) break;
					pos = nl + 1;
				}
				model.fit_warning = String(kept.data(), (intptr_t) kept.size());
			}
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(String(msg.data(), (intptr_t) msg.size()));
			model.well_identified = false;
		}
	}

	// ── Difference smooths without the main effect of their factor ──
	// Each difference curve is centred over the data (as mgcv's), so without
	// the parametric term g the levels of g are given the same mean height.
	// The model is legitimate (mgcv fits it as written), but rarely the one
	// meant: a note says so.
	if (model.smooth_terms.size() == (intptr_t) smooth_slices.size())
	{
		std::vector<String> missing;
		for (auto &sl : smooth_slices)
		{
			// (Random smooths are not centred: their differences carry their own heights.)
			if (sl.difference_from.empty() || formula.smooth[sl.smooth_index].is_factor_smooth()) continue;
			const String &g = formula.smooth[sl.smooth_index].by;
			bool main = false;
			for (intptr_t t = 0; t < formula.fixed.size() && !main; t++)
				main = !formula.fixed[t].is_interaction() && formula.fixed[t].variables[0] == g;
			if (!main && std::find(missing.begin(), missing.end(), g) == missing.end()) missing.push_back(g);
		}
		for (auto &g : missing)
		{
			String msg = String::format(
				"The difference smooths of '%s' are centered over the data, like every smooth, and the formula has no "
				"term '%s': the levels of '%s' are therefore given the same mean height, and their curves differ only "
				"in shape. Add '%s' to the formula to let their heights differ.",
				g.data(), g.data(), g.data(), g.data());
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(msg);
		}
	}

	// ── Random smooths: notes ────────────────────────────────────────
	// m= has no effect on the cubic regression spline basis (as in mgcv with
	// xt = "cr": the cr basis has a fixed second-derivative penalty); m=1
	// without xt=cr selects the thin plate version. s(g, bs=re) next to a
	// thin plate random smooth of the same g duplicates the random intercept
	// that the random smooth already contains; next to a cubic one it does
	// not (the cubic curves leave their straight line to two ridges on fixed
	// lines, neither a constant), and it is then what gives a term that
	// varies between the levels of g a standard error of the right size. A
	// cubic random smooth without s(g, bs=re) in a model with such a term
	// gets a note (simulations of batch 14 of the audit: standard errors
	// about 0.8 of the true ones, 12 to 20 % rejections of a true null).
	if (formula.has_smooth_terms())
	{
		auto note = [&](const String &msg) {
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(msg);
		};
		std::vector<std::string> done;
		auto once = [&](const String &id) {
			std::string k(id.data(), (size_t) id.size());
			if (std::find(done.begin(), done.end(), k) != done.end()) return false;
			done.push_back(k);
			return true;
		};
		// The parametric terms that do not vary within the levels of g.
		auto between_terms = [&](const String &g) {
			std::vector<String> out;
			intptr_t gcol = find_column(data, g);
			if (gcol < 0) return out;
			for (intptr_t t = 0; t < formula.fixed.size(); t++)
			{
				auto &ft = formula.fixed[t];
				bool constant = true;
				for (intptr_t v = 0; v < ft.variables.size() && constant; v++)
				{
					intptr_t vcol = find_column(data, ft.variables[v]);
					if (vcol < 0 || vcol == gcol) { constant = false; break; }
					std::map<String, String> first;
					for (intptr_t row : rows)
					{
						String lv = data.get_cell(row, gcol), val = data.get_cell(row, vcol);
						auto it = first.find(lv);
						if (it == first.end()) first.emplace(lv, val);
						else if (it->second != val) { constant = false; break; }
					}
				}
				if (constant) out.push_back(ft.to_string());
			}
			return out;
		};
		for (intptr_t i = 0; i < formula.smooth.size(); i++)
		{
			auto &st = formula.smooth[i];
			if (!st.is_factor_smooth()) continue;
			// tp: the version with a random intercept (m = 1); otherwise the cubic
			// version, whose straight lines are left to two ridges.
			const bool tp = st.fs_version() == "tp1";
			const char *which = "cubic";
			String term = st.to_string();
			if (st.m > 0 && st.fs_version() == "cr" && once(String("m|") + term))
			{
				note(String::format("The option m=%ld of the random smooth %s has no effect with xt=cr, as in mgcv: "
				                    "the cubic regression spline has its penalty on the second derivative, and leaves "
				                    "the straight line of each curve to two ridges. For the thin plate version whose "
				                    "penalty is on the first derivative and whose curves include a random intercept, "
				                    "write s(%s, %s, bs=fs, m=1).", (long) st.m, term.data(), st.variable.data(),
				                    st.factor.data()));
			}
			bool has_re = false;
			for (intptr_t j = 0; j < formula.smooth.size(); j++)
			{
				auto &re = formula.smooth[j];
				if (re.basis != "re" || re.variable != st.factor) continue;
				if (re.has_by() && re.by != st.variable) continue;
				if (!re.has_by()) has_re = true;
				String reterm = re.to_string();
				if (!once(String("re|") + reterm + "|" + st.factor + "|" + st.fs_version())) continue;
				if (tp)
				{
					// (a) A duplicate random intercept. A random slope is not
					// duplicated: the slopes of the thin plate curves are part
					// of their penalized wiggliness.
					if (re.has_by()) continue;
					note(String::format("%s duplicates the random intercept that the random smooth %s already contains: "
					                    "the curve of each level of '%s' includes a random intercept (the constant, which "
					                    "its penalty on the first derivative leaves to a ridge of its own). The model is "
					                    "fitted as written, as mgcv does, but the variance of the random intercept is then "
					                    "shared between the two terms, and neither term's is interpretable on its own. "
					                    "Remove %s unless this is intended.", reterm.data(), term.data(),
					                    st.factor.data(), reterm.data()));
				}
				else
				{
					// (b) Not a duplicate for a second-order version.
					const char *what = re.has_by() ? "random slope" : "random intercept";
					note(String::format("%s next to the random smooth %s is not a duplicate: the %s curves of %s leave "
					                    "their straight line to two ridges on two lines fixed by the basis, neither of them "
					                    "a constant, and %s adds a %s with a variance of its own. With s(%s, bs=re), a term "
					                    "that varies between the levels of '%s' (a condition between speakers, for "
					                    "example) gets a standard error of the right size. The variances of these terms "
					                    "share the straight lines, so none of them is interpretable on its own. The thin "
					                    "plate version s(%s, %s, bs=fs, m=1) includes a random intercept and needs no "
					                    "such term.", reterm.data(), term.data(), which, term.data(), reterm.data(), what,
					                    st.factor.data(), st.factor.data(), st.variable.data(), st.factor.data()));
				}
			}
			// (c) Between-level terms with the cubic version alone.
			if (tp || has_re) continue;
			bool other_tp = false;
			for (intptr_t j = 0; j < formula.smooth.size(); j++)
				other_tp = other_tp || (formula.smooth[j].is_factor_smooth() && formula.smooth[j].factor == st.factor &&
				                        formula.smooth[j].fs_version() == "tp1");
			if (other_tp) continue;
			auto between = between_terms(st.factor);
			if (between.empty() || !once(String("between|") + st.factor)) continue;
			String list;
			for (size_t b = 0; b < between.size(); b++)
			{
				if (b > 0) list.append(b + 1 == between.size() ? " and " : ", ");
				list.append("'");
				list.append(between[b]);
				list.append("'");
			}
			note(String::format("The term%s %s %s not vary within the levels of '%s' (%s between them, as a condition "
			                    "between speakers does), and the only random term of '%s' is the %s random smooth %s, "
			                    "whose curves have no random intercept of their own (their straight lines are left to two "
			                    "ridges on lines fixed by the basis). The standard error of such a term can then be too "
			                    "small: in simulations, 0.65 to 0.8 of the true one, with 12 to 20 %% rejections of a true "
			                    "null at the 5 %% level. Use the thin plate version s(%s, %s, bs=fs, m=1), whose curves "
			                    "include a random intercept, or add s(%s, bs=re).",
			                    between.size() > 1 ? "s" : "", list.data(), between.size() > 1 ? "do" : "does",
			                    st.factor.data(), between.size() > 1 ? "they vary" : "it varies", st.factor.data(), which,
			                    term.data(), st.variable.data(), st.factor.data(), st.factor.data()));
		}
	}

	// Beta responses within 1e-8 of a bound (see the validation above): the
	// fit is that of the data as given, but log y or log(1 − y) is then large
	// and these observations dominate the likelihood.
	if (beta_near_bound > 0)
	{
		const char *text = beta_near_bound == 1
			? "%ld of the %ld responses is within 1e-8 of 0 or 1: the fit uses it as it is, but its "
			  "log(y) or log(1 - y) is large, so that this observation dominates the likelihood and the estimates. "
			  "Check that it is not 0 or 1 recorded with rounding; if it is, a common remedy is to compress "
			  "the data, (y(n - 1) + 0.5)/n for n observations."
			: "%ld of the %ld responses are within 1e-8 of 0 or 1: the fit uses them as they are, but their "
			  "log(y) or log(1 - y) is large, so that these observations dominate the likelihood and the estimates. "
			  "Check that they are not 0 or 1 recorded with rounding; if they are, a common remedy is to compress "
			  "the data, (y(n - 1) + 0.5)/n for n observations.";
		String msg = String::format(text, (long) beta_near_bound, (long) dm.nobs);
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}

	// ── Degrees of freedom of the coefficient tests (Model::coef_df) ──
	//
	// Set by the engines that use a t reference (Gaussian mixed models:
	// Satterthwaite; GAMs: n − edf); here, for the others: the residual df
	// of a linear model, +∞ (standard normal) for every other frequentist
	// fit. Bayesian fits have no tests.
	if (model.coef_df.empty() && !model.is_bayesian() && model.nfixed > 0)
	{
		const bool linear = (model.family == "gaussian") && !model.has_random_effects() && model.smooth_terms.empty();
		model.coef_df = Array<double>(model.nfixed, linear ? (double) model.df_residual
		                                                    : std::numeric_limits<double>::infinity());
	}
	if (model.is_bayesian()) model.coef_df = Array<double>();

	// ── Attach metadata ──────────────────────────────────────────────

	model.formula = formula.to_string();
	model.coef_names = std::move(dm.coef_names);
	model.response_levels = std::move(dm.response_levels);
	model.variable_info = std::move(dm.variable_info);

	// The variables of random slopes that are not in the fixed part (audit
	// A7-F11): conditional prediction at new data builds the random-effects
	// row of an observation from them, as the fit built Z.
	for (intptr_t r = 0; r < formula.random.size(); r++)
	{
		auto &rt = formula.random[r];
		for (intptr_t s = 0; s < rt.slopes.size(); s++)
		{
			for (intptr_t v = 0; v < rt.slopes[s].variables.size(); v++)
			{
				const String &name = rt.slopes[s].variables[v];
				bool known = false;
				for (intptr_t i = 0; i < model.variable_info.size() && !known; i++)
					known = (model.variable_info[i].name == name);
				for (intptr_t i = 0; i < model.random_variable_info.size() && !known; i++)
					known = (model.random_variable_info[i].name == name);
				if (known) continue;
				intptr_t col = find_column(data, name);
				if (col < 0) continue;
				auto ev = expand_variable(data, col, rows, coding);
				Model::VariableInfo vi;
				vi.name = name;
				vi.numeric = ev.numeric;
				vi.levels = ev.levels;
				vi.sum_contrasts = ev.sum_contrasts;
				vi.mean = ev.numeric ? ev.mean : std::numeric_limits<double>::quiet_NaN();
				model.random_variable_info.append(std::move(vi));
			}
		}
	}

	// Units of the response and of the numeric predictors, as they are in the data now.
	auto unit_of = [&data](const String &name) {
		UnitInfo info;
		intptr_t col = find_column(data, name);
		if (col < 0) return info;
		info.unit = data.get_unit(col);
		// Only a column computed from a single one can be shown back on the original scale.
		auto origin = data.get_origin(col);
		if (!origin.single()) return info;
		info.source = origin.source;
		info.expression = origin.expression;
		info.source_unit = origin.source_unit;
		return info;
	};
	model.response_unit = unit_of(formula.response);
	for (intptr_t i = 0; i < model.variable_info.size(); i++)
		if (model.variable_info[i].numeric)
			model.variable_info[i].unit = unit_of(model.variable_info[i].name);

	// Precompute column means of the design matrix for EMMs (so they survive save/load).
	{
		intptr_t p = model.nfixed;
		intptr_t n = model.nobs;
		model.col_means = Array<double>(p, 0.0);
		for (intptr_t j = 0; j < p; j++)
		{
			double sum = 0.0;
			for (intptr_t i = 0; i < n; i++) {
				sum += model.X(i, j);
			}
			model.col_means[j] = sum / n;
		}
	}

	// For GAMs, set nfixed to the number of parametric terms only.
	// Smooth basis coefficients are reported separately via smooth_terms.
	if (formula.has_smooth_terms()) {
		model.nfixed = n_parametric;
	}

	// Record the source-table row indices for the complete cases used in
	// fitting, so downstream code can align per-observation quantities
	// (fitted values, residuals, scaled residuals, posterior predictions)
	// back to specific rows in the source DataTable. `rows` is already a
	// std::vector<intptr_t> with 0-based DataTable row indices, so the field
	// is populated by a single copy.
	model.source_rows = rows;
	model.source_row_count = data.row_count();

	// Last, so that it comes before the warnings of the engines.
	add_offset_warning(model, formula, family, off);

	return model;
}


// =====================================================================
// Data-dependent default priors
// =====================================================================
//
// The automatic priors of a Bayesian fit are set here, once the design is
// built, from the rows the fit uses (audit A5a-F13). They are weakly
// informative and do not depend on the units of the response nor on the
// origin and units of the predictors (audit A5a-F1, F2, F10), following
// Gelman et al. (2008), who rescale and centre the predictors before giving
// them a common prior; for a Gaussian response and numeric predictors this
// is the documented default of rstanarm (vignette "Prior Distributions for
// rstanarm Models"). With
//
//   s = 2.5 sd(y)                          identity link (Gaussian, Student t)
//   s = max(2.5, 2.5 sd(y on the link scale))   logit and log links
//
// (on the link scale: the logit of y clamped to [0.001, 0.999]; log(y + 0.5)
// for counts), the defaults are
//
//   intercept: N(link(mean(y)), s) on the value of the linear predictor at
//              the means of the parametric columns, a'β with
//              a = (1, x̄_1, ..., x̄_p) (FixedEffectPrior in prior.hpp), not
//              on the intercept itself: with year of birth as a predictor,
//              the line at year 0 is not the mean of the response;
//   slope j:   N(0, s / d_j), d_j the scale of its column (DesignColumn::
//              scale): 1 for the columns of a factor, the SD of a numeric
//              predictor, the product of the SDs of the numeric components
//              of an interaction (so that x:f does not depend on the origin
//              of x);
//   SD of a random effect: PC(s / d, 0.05), d the scale of the column the
//              effect multiplies (1 for intercepts and factors);
//   SD of a smooth: PC(s, 0.05) (a smooth's SD is on the scale of the
//              linear predictor already: Sørbye & Rue 2014);
//   residual SD (Gaussian) and scale σ (Student t): PC(s, 0.05).
//
// link(mean(y)) is the mean for an identity link, the logit of the share of
// ones (clamped to [0.001, 0.999]) for binomial and beta responses, the log
// of the mean count (at least 0.001) for counts. These are not brms's
// defaults (brms: Student t(3) on the intercept of the centred model, flat
// priors on coefficients, half Student t(3) on standard deviations).
//
// A prior the user sets by name replaces the automatic one; one on
// "Intercept" is a prior on the intercept itself. set_fixed(prior, mean, sd)
// (fixed_auto false) gives every slope that prior, as stated, and leaves
// the intercept its automatic prior (A5a-F9); set_variance() gives every
// standard deviation the prior as stated.
//
// Exception: binomial GAMs, whose variance components (the standard
// deviation of each smooth, see "Bayesian GAMs" in regression.cpp) get
// PC(2.5, 0.05). A binary response has no scale of its own: its "link
// scale" is the logit of 0 and 1 clamped to 0.001 and 0.999, ±6.9, whose
// SD is about 5.5 at 20% of ones, so the data-scaled prior would be
// PC(14, 0.05). On the logit scale that hardly constrains anything (a
// smooth with an SD of 14 takes probabilities from one in a million to
// certainty), and unlike a Gaussian response a small binary sample cannot
// make up for it: the likelihood keeps rising as a wiggly fit separates
// the data. On the 83 observations of the kyphosis data the smooths' SDs
// had posterior means of 2.4, 1.5 and 4.3, with intervals reaching 16.
// 2.5 is the floor of the scale above and brms's own choice for models
// with a logit link: P(SD > 2.5) = 0.05 still allows a smooth to move a
// probability from 8% to 92% within one SD on either side.
//
// Binomial mixed models keep the data-scaled prior on purpose (decided
// with the author, 06/12/2026), so s(g, bs=re) in a GAM and (1|g) in a
// mixed model have different default priors on the same standard
// deviation. A random-effect SD is estimated from many groups and does not
// run away as a smooth's can, while PC(2.5, 0.05) would shrink it when
// there are few groups: on binomial_schwa.csv, 0.71 against 0.69 with 20
// speakers, 0.25 against 0.21 with 5 (upper bounds 0.94 and 0.75). The
// difference is documented in docs/analysis.rst, under Priors.

static bool is_logit_family(const String &family) { return family == "binomial" || family == "beta"; }
static bool is_log_family(const String &family) { return family == "poisson" || family == "negbin"; }

// The fixed-effect part: s, the intercept and slope priors, the means of the
// columns. dm holds the parametric design only (before smooth bases are
// added), on the rows of the fit.
static void resolve_default_priors(PriorSpec &priors, const DesignMatrix &dm, const Formula &formula,
                                   const String &family)
{
	const intptr_t n = dm.nobs, p = dm.ncol;

	// A prior set by name that matches no coefficient (audit A5a-F11).
	for (auto &[name, np] : priors.coefficient_priors)
	{
		bool found = false;
		for (intptr_t j = 0; j < p && !found; j++) found = dm.coef_names[j] == name;
		if (!found)
		{
			std::string list;
			for (intptr_t j = 0; j < p; j++)
			{
				if (j > 0) list += ", ";
				list += str_of(dm.coef_names[j]);
			}
			throw error("No coefficient is named '%' (set_fixed): the coefficients of this model are %", name,
			            String(list.c_str()));
		}
	}

	// s and the centre of the intercept prior, on the rows of the fit.
	auto on_link_scale = [&](double v) {
		if (is_logit_family(family))
		{
			const double c = std::clamp(v, 0.001, 0.999);
			return std::log(c / (1.0 - c));
		}
		if (is_log_family(family)) return std::log(v + 0.5);
		return v;
	};
	double sum = 0.0, ysum = 0.0;
	for (intptr_t i = 0; i < n; i++)
	{
		sum += on_link_scale(dm.y[i]);
		ysum += dm.y[i];
	}
	double y_sd = 0.0;
	if (n >= 2)
	{
		const double mean_lv = sum / double(n);
		double ss = 0.0;
		for (intptr_t i = 0; i < n; i++)
		{
			const double d = on_link_scale(dm.y[i]) - mean_lv;
			ss += d * d;
		}
		y_sd = std::sqrt(ss / double(n - 1));
	}
	const bool identity = !is_logit_family(family) && !is_log_family(family);
	double scale = identity ? 2.5 * y_sd : std::max(2.5, 2.5 * y_sd);
	const bool needs_scale = priors.fixed_auto || priors.variance_auto || priors.residual_auto
	                         || (formula.intercept && priors.coefficient_priors.count(String("Intercept")) == 0);
	if (needs_scale && !(scale > 0.0 && std::isfinite(scale)))
		throw error("The response '%' is constant on the % rows used: the default priors of a Bayesian model are "
		            "scaled to its standard deviation. Set every prior with set_fixed(), set_variance() and "
		            "set_residual(), or check the data", formula.response, n);
	double centre = n > 0 ? ysum / double(n) : 0.0;
	if (is_logit_family(family))
	{
		const double c = std::clamp(centre, 0.001, 0.999);
		centre = std::log(c / (1.0 - c));
	}
	else if (is_log_family(family))
	{
		centre = std::log(std::max(centre, 0.001));
	}

	priors.resolved = true;
	priors.default_scale = scale;
	priors.coefficient_names = dm.coef_names;
	priors.auto_coefficient_priors.clear();
	priors.column_means.clear();
	priors.intercept_at_means = false;
	priors.variance_term_priors.clear();
	priors.has_smooths = formula.has_smooth_terms();
	priors.has_random_effects = formula.has_random_effects();
	priors.has_correlations = false;

	for (intptr_t j = 0; j < p; j++)
	{
		const String &name = dm.coef_names[j];
		if (priors.coefficient_priors.count(name)) continue;   // the user's prior
		NormalPrior np;
		if (name == "Intercept")
		{
			np.mean = centre;
			np.sd = scale;
			priors.auto_coefficient_priors[name] = np;
			priors.intercept_at_means = true;
		}
		else if (priors.fixed_auto)
		{
			const double d = (j < (intptr_t) dm.col_scale.size()) ? dm.col_scale[(size_t) j] : 1.0;
			np.mean = 0.0;
			np.sd = scale / ((std::isfinite(d) && d > 0.0) ? d : 1.0);
			priors.auto_coefficient_priors[name] = np;
		}
	}
	if (priors.intercept_at_means)
	{
		for (intptr_t j = 0; j < p; j++)
		{
			double m = 0.0;
			for (intptr_t i = 0; i < n; i++) m += dm.X(i, j);
			priors.column_means[dm.coef_names[j]] = n > 0 ? m / double(n) : 0.0;
		}
	}

	// The automatic slope priors are on the coefficients of the model whose
	// numeric components are centred inside every product column (see
	// FixedEffectPrior in prior.hpp): coefficient k gets the terms
	// w_kj β_j of every column j with the same factor part whose numeric
	// components include those of k, w_kj the product of the means of the
	// numeric components of j that k lacks. (Columns that are functions of the
	// same variable entered separately, x and x², cannot be recognised: the
	// prior of x is then its slope at x = 0.)
	priors.centred_terms.clear();
	if (priors.fixed_auto && (intptr_t) dm.col_numeric.size() == p)
	{
		auto sorted_names = [](const std::vector<std::pair<std::string, double>> &v) {
			std::vector<std::string> out;
			for (auto &x : v) out.push_back(x.first);
			std::sort(out.begin(), out.end());
			return out;
		};
		for (intptr_t k = 0; k < p; k++)
		{
			const String &name_k = dm.coef_names[k];
			if (name_k == "Intercept" || !priors.auto_coefficient_priors.count(name_k)) continue;
			auto fk = dm.col_factor[(size_t) k];
			std::sort(fk.begin(), fk.end());
			const auto nk = sorted_names(dm.col_numeric[(size_t) k]);
			std::vector<std::pair<String, double>> terms;
			for (intptr_t j = 0; j < p; j++)
			{
				if (j == k) continue;
				auto fj = dm.col_factor[(size_t) j];
				std::sort(fj.begin(), fj.end());
				if (fj != fk) continue;
				const auto nj = sorted_names(dm.col_numeric[(size_t) j]);
				if (nj.size() <= nk.size() || !std::includes(nj.begin(), nj.end(), nk.begin(), nk.end())) continue;
				// The means of the components of j that k lacks (a multiset difference).
				std::vector<std::string> left = nk;
				double w = 1.0;
				for (auto &[var, mean] : dm.col_numeric[(size_t) j])
				{
					auto it = std::find(left.begin(), left.end(), var);
					if (it != left.end()) left.erase(it);
					else w *= mean;
				}
				if (std::isfinite(w) && w != 0.0) terms.emplace_back(dm.coef_names[j], w);
			}
			if (!terms.empty()) priors.centred_terms[name_k] = std::move(terms);
		}
	}

	// A model without an intercept whose factor is coded as level means
	// (y ~ 0 + vowel): the automatic prior of each level mean is the one the
	// intercept would have, N(centre, s), on the level mean at the means of
	// the other predictors (the columns with no part of this factor, at their
	// means, as in the row of the intercept; its own interactions with numeric
	// predictors, at their means, by the rule above). Without this, the level
	// means of a response far from 0 were shrunk towards 0.
	if (!formula.intercept && priors.fixed_auto && (intptr_t) dm.col_numeric.size() == p
	    && (intptr_t) dm.col_factor.size() == p)
	{
		// The columns of one factor that are indicators of its levels, one per
		// row: the level-means coding.
		std::map<std::string, std::vector<intptr_t>> by_factor;
		for (intptr_t j = 0; j < p; j++)
		{
			if (!dm.col_numeric[(size_t) j].empty() || dm.col_factor[(size_t) j].size() != 1) continue;
			const std::string &part = dm.col_factor[(size_t) j][0];
			const size_t br = part.rfind('[');
			if (br == std::string::npos) continue;
			by_factor[part.substr(0, br)].push_back(j);
		}
		for (auto &[factor, cols] : by_factor)
		{
			if (cols.size() < 2) continue;
			bool level_means = true;
			for (intptr_t i = 0; i < n && level_means; i++)
			{
				double sum = 0.0;
				for (intptr_t j : cols) sum += dm.X(i, j);
				level_means = sum == 1.0;
			}
			if (!level_means) continue;
			std::vector<std::string> parts;
			for (intptr_t j : cols) parts.push_back(dm.col_factor[(size_t) j][0]);
			auto touches_factor = [&](intptr_t j) {
				for (auto &f : dm.col_factor[(size_t) j])
					if (std::find(parts.begin(), parts.end(), f) != parts.end()) return true;
				return false;
			};
			for (intptr_t k : cols)
			{
				const String &name_k = dm.coef_names[k];
				auto it = priors.auto_coefficient_priors.find(name_k);
				if (it == priors.auto_coefficient_priors.end()) continue;
				it->second.mean = centre;
				it->second.sd = scale;
				auto &terms = priors.centred_terms[name_k];   // keeps its own interactions
				for (intptr_t j = 0; j < p; j++)
				{
					if (touches_factor(j)) continue;
					double m = 0.0;
					for (intptr_t i = 0; i < n; i++) m += dm.X(i, j);
					m = n > 0 ? m / double(n) : 0.0;
					if (std::isfinite(m) && m != 0.0) terms.emplace_back(dm.coef_names[j], m);
				}
				if (terms.empty()) priors.centred_terms.erase(name_k);
			}
		}
	}

	if (priors.fixed_auto)
	{
		// The prior of a coefficient without a scale of its own (shown when
		// every slope has it).
		priors.fixed_effects.mean = 0.0;
		priors.fixed_effects.sd = scale;
	}

	if (priors.variance_auto)
	{
		const bool binomial_gam = family == "binomial" && formula.has_smooth_terms();
		priors.variance_components.type = VariancePriorType::PC;
		priors.variance_components.param1 = binomial_gam ? 2.5 : scale;   // u
		priors.variance_components.param2 = 0.05;    // alpha
	}

	if (priors.residual_auto)
	{
		priors.residual.type = VariancePriorType::PC;
		priors.residual.param1 = scale;   // u
		priors.residual.param2 = 0.05;    // alpha
	}
}

// The random-effect part: one PC(s / d, 0.05) per standard deviation, d the
// scale of the column the effect multiplies (only while variance_auto).
static void resolve_random_effect_priors(PriorSpec &priors, const std::vector<GroupingInfo> &groups)
{
	priors.variance_term_priors.clear();
	priors.random_centring.clear();
	priors.has_correlations = false;
	for (auto &g : groups) if (g.nterms >= 2) priors.has_correlations = true;
	if (!priors.variance_auto) return;

	// The automatic priors of the SDs and correlations of a term are on the
	// covariance of its effects with the numeric predictors centred inside
	// every column (the rule of the fixed effects: u_c = T u, T unit
	// triangular, D_c = T D Tᵀ; random_term_log_prior in prior.hpp), unless
	// the LKJ prior was set by the user: one parameterisation per term.
	if (priors.lkj_auto)
	{
		for (auto &g : groups) priors.random_centring.push_back(random_term_centring(g));
	}
	const double scale = priors.variance_components.param1;
	for (auto &g : groups)
	{
		for (intptr_t t = 0; t < g.nterms; t++)
		{
			double d = (t < (intptr_t) g.term_scales.size()) ? g.term_scales[(size_t) t] : 1.0;
			if (!(std::isfinite(d) && d > 0.0)) d = 1.0;
			VariancePrior vp = priors.variance_components;
			vp.param1 = scale / d;
			std::string name = "sd(" + str_of(g.term_names[t]) + "|" + str_of(g.name) + ")";
			priors.variance_term_priors.emplace_back(String(name.c_str()), vp);
		}
	}
}




// =====================================================================
// Public frequentist fit (delegates to fit_impl)
// =====================================================================

Model fit(const DataTable &data, const Formula &formula, const String &family,
          const FactorCoding &coding,
          FittingCallback progress,
          int max_iter)
{
	return fit_impl(data, formula, family, coding, progress, nullptr, max_iter);
}


Model fit(const DataTable &data, const Formula &formula, const String &family,
          const FitOptions &opts,
          const FactorCoding &coding,
          FittingCallback progress,
          int max_iter)
{
	return fit_impl(data, formula, family, coding, progress, nullptr, max_iter, &opts);
}


// =====================================================================
// Bayesian fit (INLA-style approximate Bayesian inference)
// =====================================================================
//
// For mixed models: fit_impl passes priors to mixed_model(), which
// optimizes the negative log-posterior directly. The returned model
// already has β at the posterior mode and vcov = posterior covariance
// (Henderson with prior precision). We just extract summaries.
//
// For Gaussian, binomial and Poisson models without random effects: fit_impl
// produces the MLE, then bayesian_adjust() computes the posterior (σ
// integrated out for a Gaussian response; the posterior mode by Newton's
// method otherwise).

static void bayesian_summaries(Model &model, const PriorSpec &priors)
{
	intptr_t p = model.nfixed;
	if (p <= 0) return;

	boost::math::normal_distribution<double> normal;
	double z_975 = boost::math::quantile(normal, 0.975);

	model.posterior_mean = Array<double>(p, 0.0);
	model.posterior_mode = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd = Array<double>(p, 0.0);
	model.ci_lower = Array<double>(p, 0.0);
	model.ci_upper = Array<double>(p, 0.0);
	model.pd = Array<double>(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		double mean = model.beta[j];
		double var = model.vcov(j, j);
		double sd = (var > 0) ? std::sqrt(var) : 0.0;

		model.posterior_mean[j] = mean;
		model.posterior_mode[j] = mean;    // Gaussian: mode = mean
		model.posterior_median[j] = mean;  // Gaussian: median = mean
		model.posterior_sd[j] = sd;
		model.ci_lower[j] = mean - z_975 * sd;
		model.ci_upper[j] = mean + z_975 * sd;

		if (sd > 0) {
			model.pd[j] = boost::math::cdf(normal, std::abs(mean) / sd);
		} else {
			model.pd[j] = 1.0;
		}
	}
	// The table describes N(beta, vcov) (audit A7-F9).
	model.posterior = PosteriorForm();
	model.posterior.kind = "gaussian";

	// Update se/stat for compatibility with existing display code.
	for (intptr_t j = 0; j < p; j++)
	{
		model.se[j] = model.posterior_sd[j];
		model.stat[j] = (model.se[j] > 0) ? model.beta[j] / model.se[j] : 0.0;
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}

	// Hyperparameter posteriors (variance-component SDs).
	if (model.has_random_effects())
	{
		intptr_t n_hyper = 0;
		for (intptr_t g = 0; g < model.random_effects.size(); g++) {
			n_hyper += model.random_effects[g].term_names.size();
		}
		if (model.is_gaussian()) {
			n_hyper += 1;
		}

		model.hyper_names = Array<String>(n_hyper, String());
		model.hyper_posterior_mean = Array<double>(n_hyper, 0.0);
		model.hyper_posterior_sd = Array<double>(n_hyper, std::numeric_limits<double>::quiet_NaN());
		model.hyper_ci_lower = Array<double>(n_hyper, std::numeric_limits<double>::quiet_NaN());
		model.hyper_ci_upper = Array<double>(n_hyper, std::numeric_limits<double>::quiet_NaN());

		intptr_t idx = 0;
		for (intptr_t g = 0; g < model.random_effects.size(); g++)
		{
			auto &re = model.random_effects[g];
			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				std::string name = "sd(" + std::string(re.term_names[t].data(), re.term_names[t].size())
				                 + "|" + std::string(re.group_name.data(), re.group_name.size()) + ")";
				model.hyper_names[idx] = String(name);
				model.hyper_posterior_mean[idx] = std::sqrt(std::max(re.variance[t], 0.0));
				idx++;
			}
		}

		if (model.is_gaussian())
		{
			model.hyper_names[idx] = "sd(residual)";
			model.hyper_posterior_mean[idx] = model.rse;
			idx++;
		}
	}

	// This path is only reached for NB/beta/Student without random effects;
	// the grid integration paths and bayesian_adjust cover the common cases.

	// ── WAIC ────────────────────────────────────────────────────────────
	//
	// Draw from the full posterior. model.beta and model.vcov may include
	// smooth basis coefficients for GAMs — use the full dimensions.

	if (!model.X.empty() && !model.y.empty() && model.has_vcov())
	{
		constexpr int S = 1000;
		constexpr unsigned int SEED = 12345;

		intptr_t n = model.nobs;

		// Total coefficients (parametric + smooth basis for GAMs).
		intptr_t p_draw = model.beta.size();
		if (model.X.ndim() == 2 && model.X.ncol() != p_draw)
			p_draw = model.nfixed;  // fallback

		Eigen::Map<Matrix<double>> Xm(const_cast<double *>(model.X.data()), n, p_draw);
		Eigen::Map<ColVector<double>> ym(const_cast<double *>(model.y.data()), n);

		Eigen::Map<ColVector<double>> beta_full(const_cast<double *>(model.beta.data()), p_draw);
		Eigen::Map<Matrix<double>> vcov_full(const_cast<double *>(model.vcov.data()), p_draw, p_draw);
		Eigen::LLT<Eigen::MatrixXd> chol_post(vcov_full);

		if (chol_post.info() == Eigen::Success)
		{
			// Scalar inverse link.
			std::function<double(double)> linkinv_fn;
			if (model.family == "beta") {
				linkinv_fn = [](double eta) { return 1.0 / (1.0 + std::exp(-eta)); };
			} else if (model.family == "negbin") {
				linkinv_fn = [](double eta) { return std::exp(std::clamp(eta, -30.0, 30.0)); };
			} else {
				// Student: identity link
				linkinv_fn = [](double eta) { return eta; };
			}

			std::vector<double> loglik_matrix(n * S);
			std::mt19937 rng(SEED);
			std::normal_distribution<double> std_normal(0.0, 1.0);

			for (int s = 0; s < S; s++)
			{
				Eigen::VectorXd z(p_draw);
				for (intptr_t j = 0; j < p_draw; j++)
					z[j] = std_normal(rng);

				Eigen::VectorXd beta_s = beta_full + chol_post.matrixL() * z;
				Eigen::VectorXd eta = Xm * beta_s;
				// Offset contribution: η = X β + offset. Must match the
				// convention used during fitting (see mixed_model() and the
				// offset handling in bayesian_adjust / compute_grid_waic).
				if (!model.offset.empty()) {
					Eigen::Map<const Eigen::VectorXd> off(model.offset.data(), n);
					eta += off;
				}

				for (intptr_t i = 0; i < n; i++)
				{
					double mu_i = linkinv_fn(eta[i]);
					loglik_matrix[i * S + s] = pointwise_loglik_at(ym[i], eta[i], mu_i, model);
				}
			}

			compute_waic_from_loglik(model, loglik_matrix, n, S);
			compute_loo_from_loglik(model, loglik_matrix, n, S);
		}
	}

	model.estimation = Estimation::Bayesian;
	model.priors = priors;
	model.coef_df = Array<double>();   // no tests in a Bayesian fit
}


// Post-fit diagnostic: detect prior-scale / data-scale mismatch.
//
// For identity-link Bayesian fits (Gaussian, Student), a fixed-effects prior
// whose scale is much tighter than the response scale produces a degenerate
// joint optimum: β is pulled toward the prior mean (usually 0), and the
// optimizer compensates by inflating σ so the prior-shrunken predictions
// don't look too improbable.  For Student-t specifically, ν then races to
// the upper clamp because tiny standardised residuals are maximised as
// ν → ∞.  The fit "converges" and posterior summaries print without issue,
// but the estimates are driven by the prior rather than the data.
//
// The canonical symptom is σ >> sd(y).  A healthy fit satisfies σ < sd(y):
// the residual spread after subtracting X β̂ is less than the total spread
// of y.  When σ exceeds sd(y) we know β̂ explains less variance than a
// constant-mean fit, which is only plausible when the prior is dominating.
//
// This check is Bayesian-only and advisory: we set model.prior_warning and
// continue.  Frequentist paths never enter this code.
static void check_prior_scale_mismatch(Model &model,
                                         const DataTable &data,
                                         const Formula &formula,
                                         const String &family)
{
	// Only identity-link families are susceptible: others fit coefficients
	// on the logit or log scale where N(0, 10) is a loose prior by default.
	if (family != "gaussian" && family != "student") return;

	// The residual / scale parameter σ: model.sigma in a Student model, and the posterior mean of sd(residual) in every
	// Gaussian one (that of the maximum likelihood fit does not depend on the priors).
	double sigma = 0;
	if (family == "student")
	{
		sigma = model.sigma;
	}
	else
	{
		for (intptr_t k = 0; k < model.hyper_names.size(); k++)
		{
			if (model.hyper_names[k] == String("sd(residual)"))
			{
				sigma = model.hyper_posterior_mean[k];
				break;
			}
		}
	}
	if (!(sigma > 0) || !std::isfinite(sigma)) return;

	// Compute sd(y) on the raw scale (identity link, so link scale = raw).
	intptr_t resp_col = find_column(data, formula.response);
	if (resp_col < 0) return;
	intptr_t n = data.row_count();
	if (n < 2) return;

	double sum = 0, sum2 = 0;
	intptr_t count = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double v = 0;
		if (!try_get_number(data, i, resp_col, &v)) continue;
		sum += v;
		sum2 += v * v;
		count++;
	}
	if (count < 2) return;

	double y_var = (sum2 - sum * sum / count) / (count - 1);
	double y_sd = std::sqrt(std::max(y_var, 0.0));
	if (!(y_sd > 0) || !std::isfinite(y_sd)) return;

	// Threshold: σ > 1.5 × sd(y) is a strong signal of prior-driven distortion.
	// A healthy fit typically has σ < sd(y), often considerably less once
	// fixed effects explain some variance.  We allow 1.5× slack for cases
	// where the predictors are weak but the fit is otherwise sound.
	const double sigma_threshold = 1.5 * y_sd;
	bool sigma_inflated = (sigma > sigma_threshold);

	// Student-specific: ν pinned near the upper clamp (NU_MAX = 1000) is an
	// independent signal. The 199 threshold predates the clamp being raised
	// from 200 to 1000 (see student_bounds.hpp); it is kept because any ν in
	// the hundreds already means the data carry no information on tail weight.
	bool nu_pinned = (family == "student") && (model.nu >= 199.0);

	if (!sigma_inflated && !nu_pinned) return;  // Fit looks fine, no warning.

	// Build a clear, actionable message.
	std::string msg;
	char buf[256];

	if (sigma_inflated)
	{
		snprintf(buf, sizeof(buf),
		         "Residual scale (sigma = %.3g) exceeds %.1f x sd(y) = %.3g. ",
		         sigma, 1.5, y_sd);
		msg += buf;
		msg += "This usually indicates that the fixed-effects prior is too tight "
		       "for the response scale. ";
	}

	if (nu_pinned)
	{
		msg += "The degrees-of-freedom parameter nu has converged to its upper "
		       "bound (1000), indicating the fit has collapsed to an effectively "
		       "Gaussian regime. ";
	}

	msg += "For identity-link families (Gaussian, Student t), coefficients are "
	       "on the response scale (e.g. Hz for F1 data), so a prior like N(0, 10) "
	       "shrinks coefficients toward zero while the optimizer compensates by "
	       "inflating sigma. ";

	// Recommendation tailored to what the user has set.
	if (!model.priors.fixed_auto)
	{
		msg += "Consider removing the explicit fixed-effects prior so that the "
		       "data-scaled defaults are used (N(0, 2.5 x sd(y) / sd(x)) for the "
		       "slope of a numeric predictor x), or set a prior SD comparable to "
		       "2.5 x sd(y) / sd(x). ";
	}
	else
	{
		msg += "The auto-scaled defaults were applied, so this may reflect a "
		       "genuinely ill-conditioned fit — check the frequentist version of "
		       "the same model for comparison. ";
	}

	msg += "Comparing against the frequentist fit is a reliable sanity check: "
	       "if the Bayesian estimates diverge substantially from the frequentist "
	       "estimates, the prior is driving the result.";

	model.prior_warning = String(msg.data(), msg.size());
}


// The variance inflation factors of the parametric columns other than the intercept (0 for the intercept); infinite if
// they are exactly collinear.
static Eigen::VectorXd column_vif(const Model &model, intptr_t p)
{
	const intptr_t n = model.X.nrow();
	Eigen::VectorXd vif = Eigen::VectorXd::Zero(p);
	std::vector<intptr_t> cols;
	for (intptr_t j = 0; j < p; j++)
		if (model.coef_names[j] != String("Intercept")) cols.push_back(j);
	const intptr_t q = (intptr_t) cols.size();
	if (q < 2) return vif;
	Eigen::MatrixXd Z(n, q);
	for (intptr_t k = 0; k < q; k++)
	{
		Eigen::Map<const Eigen::VectorXd> x(model.X.data() + cols[(size_t) k] * n, n);
		Z.col(k) = x.array() - x.mean();
		const double norm = Z.col(k).norm();
		if (norm > 0) Z.col(k) /= norm;
	}
	Eigen::LLT<Eigen::MatrixXd> llt(Z.transpose() * Z);
	const double inf = std::numeric_limits<double>::infinity();
	if (llt.info() != Eigen::Success)
	{
		for (intptr_t j : cols) vif[j] = inf;
		return vif;
	}
	const Eigen::MatrixXd R_inv = llt.solve(Eigen::MatrixXd::Identity(q, q));
	for (intptr_t k = 0; k < q; k++) vif[cols[(size_t) k]] = std::isfinite(R_inv(k, k)) ? R_inv(k, k) : inf;
	return vif;
}


// Post-fit diagnostic: default priors that pull the slopes of collinear predictors away from the data.
//
// The default prior of a slope, N(0, 2.5 sd(y) / sd(x)), is weak if the predictors are more or less independent. The
// coefficients of nearly collinear predictors can be much larger and compensate each other, which independent priors
// treat as implausible. The powers of a variable that is not centred (t, t², t³ with t from 0 to 1) are the typical
// case: the curve is flattened, while the residual SD hardly changes, so that check_prior_scale_mismatch does not see
// it.
//
// With V the posterior covariance of the coefficients b, Λ the precision of their prior and μ its mean, the estimate
// without the priors is, to the second order, b + H⁻¹Λ(b − μ), where H = V⁻¹ − Λ is the information of the data. With
// V = LL' and M = L'ΛL, whose eigenvalues are the share of the prior in each direction (0 to 1), H⁻¹ = L(I − M)⁻¹L'.
// This holds for every family and design, and needs no other fit.
//
// The shift is measured in standard errors of the estimate without priors. For a single coefficient it is
// |b₀|/s √(m(1 − m)), b₀ the estimate without priors, s the prior SD and m the share of the prior: scarce data alone do
// not raise it. Calibration (2027-01-01): at most 0.23 in the models of the Bayesian test suite with default priors,
// separated data and absurd offsets apart, which have warnings of their own; 0.25 with quadratic and logistic
// polynomials that are not centred; 0.03 with centred ones; 1.1 to 8.8 with cubic ones that are not. Priors that the
// user has set are left alone.
static void check_default_prior_pull(Model &model, const PriorSpec &priors)
{
	constexpr double MAX_SHIFT = 0.5;
	constexpr double COLLINEAR_VIF = 10.0;
	constexpr size_t MAX_NAMES = 6;
	const intptr_t p = model.nfixed;
	if (!model.prior_warning.empty() || !priors.fixed_auto || p < 2 || !model.converged) return;
	if (model.beta.size() < p || model.coef_names.size() < p || !model.has_vcov() || model.vcov.ndim() != 2
	    || model.vcov.nrow() < p || model.vcov.ncol() < p || model.X.empty() || model.X.ndim() != 2
	    || model.X.nrow() != model.nobs || model.X.ncol() < p)
		return;

	// Coefficients in units of their posterior SD
	Eigen::VectorXd d(p), b(p);
	for (intptr_t j = 0; j < p; j++)
	{
		const double v = model.vcov(j, j);
		if (!(v > 0) || !std::isfinite(v) || !std::isfinite(model.beta[j])) return;
		d[j] = std::sqrt(v);
		b[j] = model.beta[j];
	}
	Eigen::MatrixXd V(p, p);
	for (intptr_t i = 0; i < p; i++)
		for (intptr_t j = 0; j < p; j++) V(i, j) = 0.5 * (model.vcov(i, j) + model.vcov(j, i)) / (d[i] * d[j]);
	Eigen::LLT<Eigen::MatrixXd> llt(V);
	if (llt.info() != Eigen::Success) return;
	const Eigen::MatrixXd L = llt.matrixL();

	const FixedEffectPrior fp = resolve_fixed_prior(priors, model.coef_names, p);
	Eigen::MatrixXd Lambda = Eigen::MatrixXd::Zero(p, p);
	Eigen::VectorXd Lambda_mu = Eigen::VectorXd::Zero(p);
	fp.add_to(Lambda, &Lambda_mu);
	const Eigen::VectorXd g = d.cwiseProduct(Lambda * b - Lambda_mu);
	Lambda = d.asDiagonal() * Lambda * d.asDiagonal();

	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(L.transpose() * Lambda * L);
	if (es.info() != Eigen::Success) return;
	const Eigen::MatrixXd A = L * es.eigenvectors();   // H⁻¹ = A diag(1 / (1 − m)) A'
	const Eigen::VectorXd r = (1.0 - es.eigenvalues().array()).max(1e-8).inverse();
	const Eigen::VectorXd shift = A * r.cwiseProduct(A.transpose() * g);

	std::vector<intptr_t> moved;
	double largest = 0.0;
	Eigen::VectorXd vif;
	for (intptr_t j = 0; j < p; j++)
	{
		if (model.coef_names[j] == String("Intercept") || priors.coefficient_priors.count(model.coef_names[j])) continue;
		const double z = std::abs(shift[j]) / std::sqrt((A.row(j).array().square() * r.transpose().array()).sum());
		if (!(z > MAX_SHIFT)) continue;
		if (vif.size() == 0) vif = column_vif(model, p);
		if (!(vif[j] > COLLINEAR_VIF)) continue;
		moved.push_back(j);
		largest = std::max(largest, z);
	}
	if (moved.size() < 2) return;

	std::string names;
	const size_t shown = moved.size() > MAX_NAMES ? MAX_NAMES - 1 : moved.size();
	for (size_t k = 0; k < shown; k++)
	{
		if (k) names += (k + 1 == moved.size()) ? " and " : ", ";
		names += model.coef_names[moved[k]].data();
	}
	if (shown < moved.size()) names += " and " + std::to_string(moved.size() - shown) + " others";
	char amount[32];
	std::snprintf(amount, sizeof(amount), "%.1f", largest);
	const std::string msg = "The default priors pull the coefficients of " + names + " away from the data, by up to " + amount
		+ " standard errors. These predictors are strongly correlated, and their coefficients are larger than the priors "
		  "expect. If they are powers of the same variable, center this variable before you calculate its powers. "
		  "Otherwise, set wider priors for the slopes, and compare the estimates with those of the frequentist model.";
	model.prior_warning = String(msg.data(), (intptr_t) msg.size());
}


Model fit(const DataTable &data, const Formula &formula, const String &family,
          const PriorSpec &priors,
          const FactorCoding &coding,
          FittingCallback progress,
          int max_iter)
{
#if defined(PHON_INLA_BAYES_DIAG)
	// Waypoint [fit-entry]: captures the PriorSpec as seen by the C++ fit()
	// before the local copy and before fit_impl resolves the automatic priors.
	auto diag_dump_priors = [](const char *label, const PriorSpec &p) {
		std::fprintf(stderr,
			"[PHON_INLA_BAYES_DIAG/%s] &priors=%p"
			"  fixed_effects={mean=%.4f, sd=%.4f}"
			"  fixed_auto=%s\n",
			label, (const void *) &p,
			p.fixed_effects.mean, p.fixed_effects.sd,
			p.fixed_auto ? "true" : "false");
		std::fprintf(stderr,
			"  coefficient_priors (%zu entries):\n",
			p.coefficient_priors.size());
		for (const auto &[name, np] : p.coefficient_priors)
		{
			std::fprintf(stderr,
				"    \"%.*s\"  {mean=%.4f, sd=%.4f}  &entry=%p%s\n",
				(int) name.size(), name.data(),
				np.mean, np.sd,
				(const void *) &np,
				(np.sd > 0 && std::isfinite(np.sd)) ? "" : "  [INVALID SD]");
		}
	};
	diag_dump_priors("fit-entry", priors);
#endif

	// Values that the setters check, checked again for priors built in C++
	// or read from a saved analysis (audit A5a-F11).
	{
		std::string e = check_prior_spec(priors);
		if (!e.empty()) throw error("%", String(e.c_str()));
	}

	// The automatic priors are set by fit_impl once the design is built
	// (resolve_default_priors).
	PriorSpec scaled_priors = priors;
#if defined(PHON_INLA_BAYES_DIAG)
	diag_dump_priors("post-copy", scaled_priors);
#endif

	// For mixed models and Laplace-routed families (NB, beta, Student t):
	// fit_impl passes priors to mixed_model(), which optimizes the
	// negative log-posterior. The model already has the posterior mode.
	bool uses_laplace = formula.has_random_effects()
	                 || family == "negbin" || family == "beta" || family == "student";

	// GAMs: the smoothing penalty is an improper Gaussian prior on the basis
	// coefficients, with precision λS, and REML is the marginal likelihood
	// of the data given λ (Wood 2011; 2017, §6.10); GCV/UBRE, the
	// frequentist default, target prediction error instead. The fitters
	// take the priors, start from the REML estimate and integrate over the
	// smoothing parameters themselves (see "Bayesian GAMs" in
	// regression.cpp), so the model comes back with its posterior filled.
	const bool is_gam = formula.has_smooth_terms();
	FitOptions gam_opts;
	gam_opts.method = Method::REML;
	const FitOptions *opts = is_gam ? &gam_opts : nullptr;

	Model model = fit_impl(data, formula, family, coding, progress,
	                         (uses_laplace || is_gam) ? &scaled_priors : nullptr, max_iter, opts, &scaled_priors);

	// If the fitter already populated the posterior fields (mixed models and
	// GAMs, which integrate over their hyperparameters), there is nothing to
	// add.
	if (model.posterior_mean.empty())
	{
		if (uses_laplace)
		{
			// Extract summaries from the mode.
			bayesian_summaries(model, scaled_priors);
		}
		else
		{
			// Gaussian, binomial, Poisson without random effects (bayesian.cpp).
			bayesian_adjust(model, scaled_priors);
		}
	}

	// Post-fit diagnostic: flag suspected prior-scale mismatch for identity-link fits.
	check_prior_scale_mismatch(model, data, formula, family);
	check_default_prior_pull(model, scaled_priors);

	offset_warning_first(model);

	return model;
}

} // namespace phonometrica::stats
