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
 * Created: 21/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: internal header shared by export_r.cpp (frequentist models, fit.R) and export_stan.cpp (Bayesian models,   *
 * fit_bayes.R and the Stan files). It holds the resolved description of a model (Plan, made by make_plan), the       *
 * analysis-wide view of an export (Export) and the string helpers of the two writers. Not part of the public API:     *
 * export_r.hpp is.                                                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_EXPORT_R_INTERNAL_HPP
#define PHONOMETRICA_EXPORT_R_INTERNAL_HPP

#include <map>
#include <string>
#include <utility>
#include <vector>
#include <phon/statistics/export_r.hpp>

namespace phonometrica::stats::export_detail {

// ── String helpers (export_r.cpp) ────────────────────────────────────

std::string str(const String &s);
[[noreturn]] void fail(const std::string &msg);
// Locale-independent, shortest round-trip representation ("NA", "Inf", "-Inf" for non-finite values).
std::string fmt_num(double v);
std::string fmt_int(intptr_t v);
// An R string literal in double quotes.
std::string r_string(const std::string &s);
// A variable name as it must appear in an R formula (backticks if needed).
std::string r_name(const std::string &s);
// The R-side join key of a coefficient name (see the header of export_r.cpp).
std::string canon_key(const std::string &r_coef_name);
std::string csv_text(const std::string &s);
// c("a", "b", ...) wrapped at ~100 columns; `indent` is the column at which "c(" starts.
std::string r_char_vector(const std::vector<std::string> &items, size_t indent);
std::string col_ref(const std::string &df, const std::string &name);
// The columns of a grouping factor: {"classroom", "school"} for the synthetic
// group "classroom:school" of (1 | school/classroom), {group} otherwise.
std::vector<std::string> split_group(const String &group, bool synthetic);
// "# ── title ───" padded to ~78 columns.
std::string rule(const std::string &title);
std::string one_line(std::string s);
std::string today();
std::string phon_version();
// Create `dir` and any missing parents.
void make_directories(const String &dir);
// Atomic write; throws on failure.
void write_file(const String &path, const std::string &content);


// ── Family dispatch ──────────────────────────────────────────────────

struct FamilySpec
{
	const char *family;      // Phonometrica family
	const char *link;        // the only link the engine uses for it
	const char *glmmtmb;     // glmmTMB family constructor
	const char *glm;         // stats::glm family, or nullptr if fixed-effects fits go through glmmTMB too
	const char *mgcv;        // mgcv::gam family, for models with smooth terms
};

const FamilySpec *find_family(const String &family);

enum class Engine { Lm, Glm, GlmmTMB, Gam };


// ── Variables of the model frame ─────────────────────────────────────

struct VarDesc
{
	std::string name;
	std::string rname;                 // how R refers to it in the formula (backticked or aliased)
	std::string alias;                 // syntactic alias column, if any (see make_plan)
	intptr_t col = -1;
	bool numeric = true;
	double mean = 0;                   // numeric predictors only: over the rows of the fit
	std::vector<std::string> levels;   // categorical only, reference first
	bool predictor = false;            // used in the fixed part or as a random slope
	bool grouping = false;             // a (component of a) random-effects grouping factor
	bool response = false;
	bool offset = false;
	bool sum_contrasts = false;        // a factor coded by sum contrasts (Model::VariableInfo)
	bool ar = false;                   // an AR(1) series column (start, series id or time)
};

struct NamedColumn
{
	std::string phon;  // "vowel[e]:sex[m]"
	std::string r;     // "vowele:sexm" (with backticks where R puts them)
	// The components of the column, as in GroupingInfo (mixed_model.hpp): its
	// numeric variables, and its levels of factors ("vowel[e]", "sex[m]").
	std::vector<std::string> numeric = {}, factor = {};
};

// One smooth of a GAM, as mgcv counts them: one per s() term, or one per level
// of the by-variable for a by-factor smooth (the order of Model::smooth_terms
// and Model::smooth_log_lambda).
struct SmoothDesc
{
	std::string phon;  // "s(duration):vowel[a]"
	std::string r;     // mgcv's label, "s(duration):vowela"
	std::string phon_variable;  // Model::SmoothResult::variable: "duration:a" for a by-level
};


// ── Everything the writers need, resolved and cross-checked once ─────

struct Plan
{
	const Model *model = nullptr;
	Formula formula;
	Formula r_formula;                              // `formula` with aliased variables renamed
	const FamilySpec *fam = nullptr;
	Engine engine = Engine::Lm;
	std::vector<VarDesc> vars;                      // model-frame columns, in output order
	std::vector<NamedColumn> fixed;                 // fixed-effect coefficients
	std::vector<std::vector<NamedColumn>> re_terms; // per random-effects group
	std::vector<std::string> re_labels;             // "speaker", "school:class"
	std::vector<SmoothDesc> smooths;                // GAMs only
	// Difference smooths (y ~ g + s(x) + s(x, by=g)): the by-factor, the name
	// of its ordered copy in R and that copy's levels (reference level first).
	struct OrderedBy { std::string by, rname; std::vector<std::string> levels; };
	std::vector<OrderedBy> ordered_by;
	// Thin plate random smooths s(x, g, bs=fs, m=1) whose covariate has more
	// than 2,000 distinct values: Phonometrica built their basis on 2,000 of
	// them (thin_plate_knots), which the script passes to mgcv as knots, read from
	// a file. When another smooth of the model uses the same variable (whose
	// own basis must not receive these knots), the random smooth uses a copy
	// of the column, `rname`.
	struct TpKnots { std::string var, rname; bool copy = false; std::vector<double> knots; };
	std::vector<TpKnots> tp_knots;
	bool student_scaled = false;

	const TpKnots *tp_knots_of(const std::string &var) const
	{
		for (auto &t : tp_knots)
			if (t.var == var) return &t;
		return nullptr;
	}

	const VarDesc *var(const std::string &name) const
	{
		for (auto &v : vars)
			if (v.name == name) return &v;
		return nullptr;
	}
};

// The plan of one model; throws std::runtime_error with a user-facing reason
// if the model cannot be exported (r_export_blocker, or data that changed).
Plan make_plan(const Model &model, const DataTable &data, const ExportROptions &opts);


// ── Analysis-wide view ───────────────────────────────────────────────

// A column of data.csv: the union of what the exported models need.
struct Column
{
	std::string name;
	intptr_t col = -1;
	bool any_numeric = false;       // numeric in at least one model
	bool any_categorical = false;   // categorical (or grouping) in at least one model
	std::vector<std::string> levels;
	std::string alias;              // syntactic copy for glmmTMB random slopes

	bool text() const { return any_categorical; }
	bool mixed() const { return any_numeric && any_categorical; }
};

struct Export
{
	std::vector<Plan> plans;
	std::vector<std::string> ids;      // "m3": the model's position in the analysis
	std::vector<std::string> labels;   // display labels
	std::vector<Column> columns;
	std::vector<intptr_t> rows;        // union of the models' rows, sorted
	std::vector<std::pair<std::string, std::string>> skipped;  // (label, reason)
	std::vector<bool> skipped_bayesian;  // parallel to `skipped`: the model left out is a Bayesian fit

	void skip(const std::string &label, const std::string &reason, bool bayesian)
	{
		skipped.push_back({label, reason});
		skipped_bayesian.push_back(bayesian);
	}

	bool is_bayesian(size_t k) const { return plans[k].model->is_bayesian(); }
	bool any_bayesian() const
	{
		for (size_t k = 0; k < plans.size(); k++)
			if (is_bayesian(k)) return true;
		return false;
	}
	bool any_frequentist() const
	{
		for (size_t k = 0; k < plans.size(); k++)
			if (!is_bayesian(k)) return true;
		return false;
	}

	Column *column(const std::string &name)
	{
		for (auto &c : columns)
			if (c.name == name) return &c;
		return nullptr;
	}
	bool any_engine(Engine e) const
	{
		for (auto &p : plans)
			if (p.engine == e) return true;
		return false;
	}
	bool any_glmmtmb() const { return any_engine(Engine::GlmmTMB); }
	bool any_gam() const { return any_engine(Engine::Gam); }
};

// Build the analysis-wide view: columns, union of rows, levels. A model whose
// rows could not be reproduced by complete.cases() on the union is skipped.
void build_columns(Export &ex, const DataTable &data, const ExportROptions &opts);

// The "Data" section of an R script: reads data.csv with explicit column
// classes and gives every categorical column its levels (the same text in
// fit.R and fit_bayes.R).
std::string make_data_section(const Export &ex);

// The lines of an R script that select the rows of model k in a data frame
// named "d<idx>" (complete cases, levels dropped, row count checked), convert
// the columns whose type differs between models, give their contrast matrix to
// the factors with sum contrasts and add the syntactic aliases.
std::string make_rows_block(const Export &ex, size_t k);

// The comment that precedes options(contrasts = ...) in an R script.
std::string treatment_contrasts_comment(const Export &ex);

// The lines of an R script that add to the data frame `df` the ordered copy of
// each by-factor of difference smooths, for which mgcv builds no smooth for the
// reference level (empty without such smooths).
std::string make_ordered_by_block(const Plan &plan, const std::string &df);

// The lines of an R script that read the knots of the thin plate random smooths
// of model k (see Plan::TpKnots) and add to the data frame `df` the copies of
// their covariates, if any. `knots_arg` receives the elements of the list to
// pass to mgcv as `knots`. Both are empty without such smooths.
std::string make_knots_block(const Export &ex, size_t k, const std::string &df, std::string &knots_arg);

} // namespace phonometrica::stats::export_detail

#endif // PHONOMETRICA_EXPORT_R_INTERNAL_HPP
