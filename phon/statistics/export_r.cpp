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
 * Created: 21/11/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see export_r.hpp.                                                                                          *
 *                                                                                                                     *
 * The generated script must fit *the same model on the same rows*, or the comparison manufactures a discrepancy that  *
 * is not a bug. Each rule below closes one way in which the R fit could silently differ:                              *
 *                                                                                                                     *
 *   rows            data.csv is the model frame (Model::source_rows), not the source table.                           *
 *   column types    read.csv gets an explicit colClasses, so a categorical column with numeric-looking codes ("01",   *
 *                   "1.0") stays a string and groups exactly as Phonometrica grouped it.                              *
 *   column names    check.names = FALSE, and non-syntactic names are written in backticks.                            *
 *   factor levels   every categorical variable gets factor(..., levels = ...) with Phonometrica's order, which puts    *
 *                   a user-set reference level first.                                                                 *
 *   contrasts       options(contrasts = ...) is reset, in case the user's .Rprofile changed it; a factor with sum     *
 *                   contrasts gets its contrast matrix.                                                               *
 *   coding          Phonometrica codes factors by R's own margin rule (full_dummy_coding, formula.hpp), so a formula  *
 *                   without an intercept or without its lower-order terms has the same columns in both programs;    *
 *                   compute_names derives the expected names with the same rule.                                      *
 *   method          REML/ML is always written out.                                                                    *
 *   Student t       glmmTMB's t_family diverges on a Hz-scale response, so the script fits a standardized response    *
 *                   and transforms back (exact for a location-scale family).                                          *
 *   smooths         GAMs go to mgcv::gam() with the basis spelled out (s(x) is "cr" here, "tp" in mgcv) and the       *
 *                   same criterion (GCV.Cp, REML or ML). mgcv cannot read non-syntactic names in such a formula, so   *
 *                   script aliases them. Compared per smooth: EDF and log10(sp), keyed by mgcv's label.               *
 *   AR(1)           Gaussian GAMs with AR(1) residuals go to mgcv::bam(rho, AR.start, discrete = FALSE). The series   *
 *                   columns are exported with the model; the script sorts by series and time if Phonometrica did,    *
 *                   rebuilds AR.start, and uses Phonometrica's rho (estimated or not). The fit itself reimplements   *
 *                   bam()'s AR(1) model (mgcv, by Simon N. Wood, GPL-2+): see penalized_lm() in regression.cpp.      *
 *                                                                                                                     *
 * Coefficients are joined on a canonical R-side key: the R coefficient name without backticks, with the components of *
 * an interaction sorted bytewise (R orders interaction components by first appearance in the formula, which need not  *
 * be Phonometrica's order). Random-effect groups are joined by position, because glmmTMB passes group names through   *
 * make.names() (so "school:class" becomes "school.class" and a repeated "speaker" becomes "speaker.1").               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <phon/statistics/export_r.hpp>
#include <phon/statistics/export_r_internal.hpp>
#include <phon/statistics/export_stan.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/engine/types/file.hpp>

namespace phonometrica::stats {

// Shared with export_stan.cpp through export_r_internal.hpp, which defines the structures (Plan, Export, ...).
namespace export_detail {

// ─────────────────────────────────────────────────────────────────────
// Small string helpers. Everything is assembled in std::string and only
// converted to String at the API boundary.
// ─────────────────────────────────────────────────────────────────────

std::string str(const String &s)
{
	return std::string(s.data(), static_cast<size_t>(s.size()));
}

[[noreturn]] void fail(const std::string &msg)
{
	throw std::runtime_error(msg);
}

bool is_missing_cell(const String &cell)
{
	// The fitting code's list (DataTable::is_missing_value_token).
	return DataTable::is_missing_value_token(cell.view());
}

// Parse a cell exactly as fitting.cpp does (String::to_float, finite only).
bool parse_cell(const String &cell, double *out)
{
	if (is_missing_cell(cell)) return false;
	bool ok = false;
	double v = cell.to_float(&ok);
	if (!ok || !std::isfinite(v)) return false;
	*out = v;
	return true;
}

// Read cell (r, col) as fitting.cpp does: at full precision (get_number(), not the display text of a concordance),
// finite only.
bool read_number(const DataTable &data, intptr_t r, intptr_t col, double *out)
{
	double v = data.get_number(r, col);
	if (!std::isfinite(v)) return false;
	*out = v;
	return true;
}

// Locale-independent, shortest round-trip representation. The GUI runs
// under the user's locale (setlocale(LC_ALL, "") on Unix), so printf-style
// formatting would write "1,5" under a French locale.
std::string fmt_num(double v)
{
	if (std::isnan(v)) return "NA";
	if (std::isinf(v)) return v > 0 ? "Inf" : "-Inf";
	char buf[64];
	auto res = std::to_chars(buf, buf + sizeof buf, v);
	return std::string(buf, res.ptr);
}

std::string fmt_int(intptr_t v)
{
	return std::to_string(static_cast<long long>(v));
}

// An R string literal in double quotes.
std::string r_string(const std::string &s)
{
	std::string out = "\"";
	for (unsigned char c : s)
	{
		switch (c)
		{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (c < 0x20 || c == 0x7f)
				{
					char buf[8];
					std::snprintf(buf, sizeof buf, "\\x%02x", c);
					out += buf;
				}
				else
				{
					out += static_cast<char>(c);
				}
		}
	}
	out += "\"";
	return out;
}

// A variable name as it must appear in an R formula (backticks if needed).
std::string r_name(const std::string &s)
{
	return str(r_quote_name(String(s.c_str(), static_cast<intptr_t>(s.size()))));
}

// The R-side join key of a coefficient or random-effect term name: drop
// backticks, split on ':', sort the components bytewise, rejoin. The R
// script applies the identical transform to R's own names (.canon()).
std::string canon_key(const std::string &r_coef_name)
{
	std::string s;
	for (char c : r_coef_name)
		if (c != '`') s += c;
	std::vector<std::string> parts;
	size_t start = 0;
	for (size_t i = 0; i <= s.size(); i++)
	{
		if (i == s.size() || s[i] == ':')
		{
			parts.push_back(s.substr(start, i - start));
			start = i + 1;
		}
	}
	std::sort(parts.begin(), parts.end());
	std::string out;
	for (size_t i = 0; i < parts.size(); i++)
	{
		if (i) out += ':';
		out += parts[i];
	}
	return out;
}

std::string csv_text(const std::string &s)
{
	std::string out = "\"";
	for (char c : s)
	{
		if (c == '"') out += '"';
		out += c;
	}
	out += "\"";
	return out;
}

std::vector<std::string> split_group(const String &group, bool synthetic)
{
	std::vector<std::string> parts;
	std::string g = str(group);
	if (!synthetic)
	{
		parts.push_back(g);
		return parts;
	}
	size_t start = 0;
	for (size_t i = 0; i <= g.size(); i++)
	{
		if (i == g.size() || g[i] == ':')
		{
			if (i > start) parts.push_back(g.substr(start, i - start));
			start = i + 1;
		}
	}
	return parts;
}


// ─────────────────────────────────────────────────────────────────────
// Family dispatch
// ─────────────────────────────────────────────────────────────────────

const FamilySpec *find_family(const String &family)
{
	static const FamilySpec specs[] = {
		{"gaussian", "identity", "gaussian()", nullptr /* lm() */, "gaussian(link = \"identity\")"},
		{"binomial", "logit", "binomial(link = \"logit\")", "binomial(link = \"logit\")", "binomial(link = \"logit\")"},
		{"poisson", "log", "poisson(link = \"log\")", "poisson(link = \"log\")", "poisson(link = \"log\")"},
		{"negbin", "log", "nbinom2(link = \"log\")", nullptr, "nb(link = \"log\")"},
		{"beta", "logit", "beta_family(link = \"logit\")", nullptr, "betar(link = \"logit\")"},
		{"student", "identity", "t_family(link = \"identity\")", nullptr, "scat(link = \"identity\")"},
	};
	for (auto &s : specs)
		if (family == s.family) return &s;
	return nullptr;
}


Engine choose_engine(const Model &m)
{
	// Smooth terms: mgcv::gam(). Phonometrica refuses smooth terms together with
	// (1 | g) random effects (random effects go in as s(g, bs = "re")).
	if (m.has_smooth_terms()) return Engine::Gam;
	if (m.has_random_effects()) return Engine::GlmmTMB;
	if (m.family == "gaussian") return Engine::Lm;
	if (m.family == "binomial" || m.family == "poisson") return Engine::Glm;
	// negbin, beta, student: the engine always takes the unified Laplace path
	// for families with a dispersion parameter, so glmmTMB is the like-for-like
	// comparison even without random effects (MASS::glm.nb and betareg are not).
	return Engine::GlmmTMB;
}


// ─────────────────────────────────────────────────────────────────────
// Variables of the model frame
// ─────────────────────────────────────────────────────────────────────

intptr_t find_column(const DataTable &data, const std::string &name)
{
	for (intptr_t j = 0; j < data.column_count(); j++)
		if (str(data.get_header(j)) == name) return j;
	return -1;
}

// Same rule and ordering as fitting.cpp's is_numeric_column / extract_levels:
// numeric iff every non-missing cell of the used rows parses; levels sorted
// bytewise with the user's reference level first.
void describe(VarDesc &v, const DataTable &data, const std::vector<intptr_t> &rows,
              const std::map<String, String> &reference_levels)
{
	v.numeric = true;
	for (intptr_t r : rows)
	{
		String cell = data.get_cell(r, v.col);
		if (is_missing_cell(cell)) continue;
		double x;
		if (!parse_cell(cell, &x))
		{
			v.numeric = false;
			break;
		}
	}
	if (v.numeric) return;

	std::set<std::string> seen;
	for (intptr_t r : rows) seen.insert(str(data.get_cell(r, v.col)));
	std::string ref;
	auto it = reference_levels.find(String(v.name.c_str()));
	if (it != reference_levels.end()) ref = str(it->second);
	v.levels.clear();
	if (!ref.empty() && seen.count(ref)) v.levels.push_back(ref);
	for (auto &s : seen)
		if (s != ref || ref.empty()) v.levels.push_back(s);
}


// ─────────────────────────────────────────────────────────────────────
// Design-term enumeration (the source of both naming schemes)
// ─────────────────────────────────────────────────────────────────────

// The name of the column of a level in R's matrix of sum contrasts. R appends it
// to the name of the factor, which gives Phonometrica's name of the coefficient.
std::string sum_contrast_column(const std::string &level)
{
	return "[" + level + "-mean]";
}

// Columns of one term, in the engine's order (build_interaction: the first
// component varies slowest). `full_rank` mirrors expand_variable's flag.
// The columns of one term; full[i] says whether factor i is coded by one
// indicator per level (true) or by contrasts. A sum contrast has the same name
// in R, whose contrast matrix has the columns "[i-mean]", ... (see
// make_rows_block).
std::vector<NamedColumn> term_columns(const std::vector<const VarDesc *> &vars, const std::vector<bool> &full)
{
	std::vector<NamedColumn> result{{"", ""}};
	bool first = true;
	for (size_t i = 0; i < vars.size(); i++)
	{
		const VarDesc *v = vars[i];
		std::vector<NamedColumn> one;
		if (v->numeric)
		{
			one.push_back({v->name, v->rname, {v->name}, {}});
		}
		else
		{
			const bool sum = v->sum_contrasts && !full[i];
			for (size_t k = full[i] ? 0 : 1; k < v->levels.size(); k++)
			{
				const std::string phon = str(factor_column_name(String(v->name.c_str()), String(v->levels[k].c_str()), sum));
				one.push_back({phon, v->rname + (sum ? sum_contrast_column(v->levels[k]) : v->levels[k]), {}, {phon}});
			}
		}
		std::vector<NamedColumn> crossed;
		for (auto &l : result)
			for (auto &o : one)
			{
				NamedColumn c{first ? o.phon : l.phon + ":" + o.phon, first ? o.r : l.r + ":" + o.r, l.numeric, l.factor};
				c.numeric.insert(c.numeric.end(), o.numeric.begin(), o.numeric.end());
				c.factor.insert(c.factor.end(), o.factor.begin(), o.factor.end());
				crossed.push_back(std::move(c));
			}
		result = std::move(crossed);
		first = false;
	}
	return result;
}


// ─────────────────────────────────────────────────────────────────────
// Everything the writers need, resolved and cross-checked once.
// ─────────────────────────────────────────────────────────────────────

VarDesc &add_var(std::vector<VarDesc> &vars, const DataTable &data, const std::string &name)
{
	for (auto &v : vars)
		if (v.name == name) return v;
	VarDesc v;
	v.name = name;
	v.col = find_column(data, name);
	if (v.col < 0)
		fail("The column '" + name + "' used by this model is no longer in the data. "
		     "Refit the model before exporting it.");
	vars.push_back(std::move(v));
	return vars.back();
}

// Phonometrica's and R's names for every fixed-effect coefficient and every
// random-effect term, from the formula and the variables' current R names.
void compute_names(Plan &plan)
{
	const Formula &f = plan.formula;
	plan.fixed.clear();
	plan.re_terms.clear();
	plan.re_labels.clear();
	plan.smooths.clear();
	plan.ordered_by.clear();
	// Factors are coded by R's margin rule, as at fit time (full_dummy_coding).
	auto is_factor = [&](const String &v) {
		auto *d = plan.var(str(v));
		return d && !d->numeric;
	};
	auto add_terms = [&](const Array<FixedTerm> &terms, bool intercept, std::vector<NamedColumn> &out) {
		auto coding = full_dummy_coding(terms, intercept, is_factor);
		for (intptr_t i = 0; i < terms.size(); i++)
		{
			std::vector<const VarDesc *> comps;
			for (auto &v : terms[i].variables) comps.push_back(plan.var(str(v)));
			for (auto &c : term_columns(comps, coding[(size_t) i])) out.push_back(c);
		}
	};
	if (f.intercept) plan.fixed.push_back({"Intercept", "(Intercept)"});
	add_terms(f.fixed, f.intercept, plan.fixed);
	// mgcv labels a smooth "s(x)", "s(x):g<level>" for a level of a by-factor and
	// "s(g):x" for a numeric by-variable (a random slope with bs = "re").
	// A tensor product smooth is "te(x,z)" (or "ti(x,z)") in mgcv, its
	// margins joined by ',' without spaces, as Phonometrica's
	// SmoothResult::variable.
	for (auto &st : f.smooth)
	{
		std::string xname, xrname;
		auto cov = st.covariates();
		for (intptr_t c = 0; c < cov.size(); c++)
		{
			const VarDesc *x = plan.var(str(cov[c]));
			if (c > 0) { xname += ","; xrname += ","; }
			xname += x->name;
			xrname += x->rname;
		}
		std::string head = str(st.head());
		std::string p = head + xname + ")", r = head + xrname + ")";
		if (st.is_factor_smooth())
		{
			// A random smooth: "s(x, g, bs=fs)" (", m=1)" for the thin plate
			// version) in Phonometrica, "s(x,g)" in mgcv (with the copy of x
			// that carries the knots of a thin plate basis, if any).
			const VarDesc *g = plan.var(str(st.factor));
			const bool tp = st.fs_basis() == "tp";
			p = "s(" + xname + ", " + g->name + factor_smooth_label_tail(st.fs_version());
			const Plan::TpKnots *tk = tp ? plan.tp_knots_of(xname) : nullptr;
			r = "s(" + (tk && tk->copy ? tk->rname : xrname) + "," + g->rname + ")";
		}
		const VarDesc *by = st.has_by() ? plan.var(str(st.by)) : nullptr;
		if (!by)
			plan.smooths.push_back({p, r, xname});
		else if (by->numeric)
			plan.smooths.push_back({p + ":" + by->name, r + ":" + by->rname, xname});
		else
		{
			// A difference smooth (the fit left out the reference level of the
			// by-factor because another smooth of the same variable comes first):
			// in R, by = an ordered copy of the factor with that level first,
			// for which mgcv builds no smooth for the first level. mgcv labels
			// its smooths "s(x):<copy><level>".
			std::string ref;
			for (auto &sm : plan.model->smooth_terms)
			{
				if (!sm.is_difference() || sm.by != st.by || sm.factor != st.factor) continue;
				auto key = smooth_term_key(sm);
				if (str(key.variable) == xname && std::string(sm.label_head()) == head) ref = str(sm.difference_from);
			}
			if (ref.empty())
			{
				for (auto &lv : by->levels)
					plan.smooths.push_back({p + ":" + by->name + "[" + lv + "]", r + ":" + by->rname + lv, xname + ":" + lv});
				continue;
			}
			std::string ord;
			for (auto &o : plan.ordered_by)
				if (o.by == by->name) ord = o.rname;
			if (ord.empty())
			{
				std::string base = by->rname + ".ord";
				ord = base;
				for (int k = 2; plan.var(ord) || r_name(ord) != ord; k++) ord = base + std::to_string(k);
				Plan::OrderedBy o;
				o.by = by->name;
				o.rname = ord;
				o.levels.push_back(ref);
				for (auto &lv : by->levels)
					if (lv != ref) o.levels.push_back(lv);
				plan.ordered_by.push_back(std::move(o));
			}
			for (auto &lv : by->levels)
				if (lv != ref)
					plan.smooths.push_back({p + ":" + by->name + "[" + lv + "-" + ref + "]", r + ":" + ord + lv,
					                        xname + ":" + lv});
			// plan.r_formula has the terms of plan.formula, in the same order.
			const intptr_t si = &st - &f.smooth[0];
			if (si < plan.r_formula.smooth.size()) plan.r_formula.smooth[si].by = String(ord.c_str());
		}
	}
	for (intptr_t k = 0; k < f.random.size(); k++)
	{
		const auto &rt = f.random[k];
		std::vector<NamedColumn> cols;
		if (rt.intercept) cols.push_back({"Intercept", "(Intercept)"});
		add_terms(rt.slopes, rt.intercept, cols);
		plan.re_terms.push_back(std::move(cols));
		plan.re_labels.push_back(k < plan.model->random_effects.size()
		                         ? str(plan.model->random_effects[k].group_name) : str(rt.group));
	}
}

const char *stale_data_hint = " The data has probably changed since the model was fitted: refit it, then export again.";

Plan make_plan(const Model &model, const DataTable &data, const ExportROptions &opts)
{
	String blocker = r_export_blocker(model);
	if (!blocker.empty()) fail(str(blocker));

	Plan plan;
	plan.model = &model;
	plan.formula = Formula::parse(model.formula);
	plan.fam = find_family(model.family);
	plan.engine = choose_engine(model);
	// Random smooths: the basis is the one the model was fitted with, which
	// the formula alone does not tell when the meaning of its spelling
	// changed after the fit (s(x, g, bs=fs, m=1) was fitted on the cubic
	// basis before the thin plate version existed).
	spell_random_smooths_as_fitted(plan.formula, model);
	for (auto &st : plan.formula.smooth)
	{
		if (!st.is_factor_smooth()) continue;
		for (auto &sm : model.smooth_terms)
		{
			if (!sm.is_factor_smooth() || sm.factor != st.factor || smooth_term_key(sm).variable != st.variable)
				continue;
			const bool tp = sm.basis_data.is_thin_plate();
			// More than 2,000 distinct values: the knots Phonometrica used.
			if (tp && sm.basis_data.knots.size() >= thin_plate_max_knots && !plan.tp_knots_of(str(st.variable)))
			{
				Plan::TpKnots tk;
				tk.var = str(st.variable);
				for (intptr_t j = 0; j < sm.basis_data.knots.size(); j++) tk.knots.push_back(sm.basis_data.knots[j]);
				for (auto &o : plan.formula.smooth)
				{
					if (o.is_factor_smooth() && o.fs_basis() == "tp" && o.variable == st.variable) continue;
					for (auto &c : o.covariates())
						if (c == st.variable) tk.copy = true;
				}
				plan.tp_knots.push_back(std::move(tk));
			}
			break;
		}
	}
	const Formula &f = plan.formula;

	// ── Rows ──────────────────────────────────────────────────────────
	const auto &rows = model.source_rows;
	if (static_cast<intptr_t>(rows.size()) != model.nobs)
		fail("This model's record of the rows it was fitted on is inconsistent (" + fmt_int(rows.size()) +
		     " rows for n = " + fmt_int(model.nobs) + ")." + stale_data_hint);
	for (intptr_t r : rows)
		if (r < 0 || r >= data.row_count())
			fail(std::string("The model refers to rows that are no longer in the data.") + stale_data_hint);

	// ── Columns, in a stable, readable order ─────────────────────────
	{
		auto &v = add_var(plan.vars, data, str(f.response));
		v.response = true;
	}
	auto add_predictor = [&](const String &name) { add_var(plan.vars, data, str(name)).predictor = true; };
	for (auto &t : f.fixed)
		for (auto &v : t.variables) add_predictor(v);
	for (auto &rt : f.random)
		for (auto &t : rt.slopes)
			for (auto &v : t.variables) add_predictor(v);
	for (auto &st : f.smooth)
	{
		for (auto &v : st.covariates()) add_predictor(v);
		if (st.is_factor_smooth()) add_predictor(st.factor);   // a random smooth's grouping factor
		if (st.has_by()) add_predictor(st.by);
	}
	for (auto &rt : f.random)
		for (auto &g : split_group(rt.group, rt.is_synthetic_group))
			add_var(plan.vars, data, g).grouping = true;
	if (f.has_offset()) add_var(plan.vars, data, str(f.offset)).offset = true;
	// AR(1) series columns: part of the model's complete cases in Phonometrica,
	// and needed in R to rebuild AR.start.
	if (model.has_ar())
		for (auto *c : {&model.ar.start, &model.ar.series, &model.ar.time})
			if (!c->empty()) add_var(plan.vars, data, str(*c)).ar = true;

	for (auto &v : plan.vars)
	{
		if (v.grouping && !v.predictor && !v.response && !v.offset)
		{
			// Grouping is by cell string, as in build_grouping: always text.
			v.numeric = false;
			std::set<std::string> seen;
			for (intptr_t r : rows) seen.insert(str(data.get_cell(r, v.col)));
			v.levels.assign(seen.begin(), seen.end());
			continue;
		}
		describe(v, data, rows, opts.reference_levels);
		if (v.numeric && v.predictor && !rows.empty())
		{
			// As in expand_variable() (fitting.cpp). A missing cell is refused below.
			double sum = 0, x = 0;
			for (intptr_t r : rows)
				if (read_number(data, r, v.col, &x)) sum += x;
			v.mean = sum / double(rows.size());
		}
	}

	// R names (aliases for non-syntactic random-slope names are decided
	// across the whole export, see apply_aliases).
	for (auto &v : plan.vars) v.rname = r_name(v.name);
	plan.r_formula = f;

	// Every exported cell must be present (the rows are complete cases).
	for (auto &v : plan.vars)
		for (intptr_t r : rows)
			if (is_missing_cell(data.get_cell(r, v.col)))
				fail("Column '" + v.name + "' has a missing value in a row the model was fitted on." +
				     stale_data_hint);

	// ── Response ─────────────────────────────────────────────────────
	{
		VarDesc &resp = plan.vars.front();
		if (!model.response_levels.empty())
		{
			if (resp.numeric || model.response_levels.size() != 2)
				fail(std::string("The response no longer matches the fitted model.") + stale_data_hint);
			resp.levels = {str(model.response_levels[0]), str(model.response_levels[1])};
			std::set<std::string> seen;
			for (intptr_t r : rows) seen.insert(str(data.get_cell(r, resp.col)));
			for (auto &s : seen)
				if (s != resp.levels[0] && s != resp.levels[1])
					fail("The response '" + resp.name + "' has a value ('" + s +
					     "') that was not present when the model was fitted." + stale_data_hint);
		}
		else if (!resp.numeric)
		{
			fail(std::string("The response is no longer numeric.") + stale_data_hint);
		}

		// Spot-check the response against the stored y vector, when present.
		if (model.y.size() == model.nobs)
		{
			for (intptr_t i = 0; i < model.nobs; i++)
			{
				String cell = data.get_cell(rows[i], resp.col);
				double expected = model.y[i];
				double got;
				if (!model.response_levels.empty())
					got = (str(cell) == resp.levels[1]) ? 1.0 : 0.0;
				else if (!read_number(data, rows[i], resp.col, &got))
					got = std::nan("");
				if (!(std::abs(got - expected) <= 1e-9 * std::max(1.0, std::abs(expected))))
					fail("The response values in the data differ from those the model was fitted on." +
					     std::string(stale_data_hint));
			}
		}
	}

	// The contrasts of the factors, as recorded by the fit.
	for (auto *infos : {&model.variable_info, &model.random_variable_info})
		for (auto &vi : *infos)
			for (auto &v : plan.vars)
				if (v.name == str(vi.name)) v.sum_contrasts = vi.sum_contrasts && !v.numeric;

	// ── Cross-check the predictors against the model's own metadata ──
	for (auto &vi : model.variable_info)
	{
		const VarDesc *v = plan.var(str(vi.name));
		if (!v) continue;
		bool same = v->numeric == vi.numeric;
		if (same && !v->numeric)
		{
			same = static_cast<intptr_t>(v->levels.size()) == vi.levels.size();
			for (intptr_t k = 0; same && k < vi.levels.size(); k++)
				same = v->levels[k] == str(vi.levels[k]);
		}
		if (!same)
			fail("The variable '" + v->name + "' no longer has the type or levels it had when the model was fitted." +
			     stale_data_hint);
	}

	// ── Coefficient and random-effect term names ─────────────────────
	if (static_cast<intptr_t>(f.random.size()) != model.random_effects.size())
		fail(std::string("The random effects of this model do not match its formula.") + stale_data_hint);
	compute_names(plan);

	// A GAM's coefficients are the parametric ones, then the smooths' basis
	// coefficients ("s(duration).1", ...), which are not compared.
	intptr_t n_basis = 0;
	for (auto &sm : model.smooth_terms) n_basis += sm.col_count;
	bool names_ok = static_cast<intptr_t>(plan.fixed.size()) + n_basis == model.coef_names.size() &&
	                model.beta.size() == model.coef_names.size() && model.se.size() == model.coef_names.size();
	for (size_t i = 0; names_ok && i < plan.fixed.size(); i++)
		names_ok = plan.fixed[i].phon == str(model.coef_names[i]);
	for (intptr_t i = static_cast<intptr_t>(plan.fixed.size()); names_ok && i < model.coef_names.size(); i++)
	{
		std::string cn = str(model.coef_names[i]);
		names_ok = cn.compare(0, 2, "s(") == 0 || cn.compare(0, 3, "te(") == 0 || cn.compare(0, 3, "ti(") == 0;
	}
	if (!names_ok)
		fail(std::string("The fixed-effect coefficients of this model do not match its formula and data.") +
		     stale_data_hint);

	for (intptr_t k = 0; k < model.random_effects.size(); k++)
	{
		const auto &grp = model.random_effects[k];
		const auto &cols = plan.re_terms[k];
		bool ok = static_cast<intptr_t>(cols.size()) == grp.term_names.size() &&
		          grp.variance.size() == grp.term_names.size();
		for (size_t i = 0; ok && i < cols.size(); i++)
			ok = cols[i].phon == str(grp.term_names[i]);
		if (!ok)
			fail("The random effects for '" + str(grp.group_name) + "' do not match the formula and data." +
			     stale_data_hint);
	}

	bool smooths_ok = static_cast<intptr_t>(plan.smooths.size()) == model.smooth_terms.size() &&
	                  model.smooth_log_lambda.size() == model.smooth_lambda_count();
	for (size_t i = 0; smooths_ok && i < plan.smooths.size(); i++)
		smooths_ok = plan.smooths[i].phon_variable == str(model.smooth_terms[i].variable);
	if (!smooths_ok)
		fail(std::string("The smooth terms of this model do not match its formula and data.") + stale_data_hint);

	plan.student_scaled = model.family == "student" && plan.engine != Engine::Gam;
	return plan;
}


// ─────────────────────────────────────────────────────────────────────
// Writers
// ─────────────────────────────────────────────────────────────────────

// Create `dir` and any missing parents.
void make_directories(const String &dir)
{
	if (dir.empty() || filesystem::exists(dir)) return;
	std::string d = str(dir);
	while (d.size() > 1 && filesystem::is_separator(d.back())) d.pop_back();
	if (d.size() != static_cast<size_t>(dir.size()))
	{
		make_directories(String(d.c_str()));
		return;
	}
	String parent = filesystem::directory_name(dir);
	if (!parent.empty() && parent != dir) make_directories(parent);
	filesystem::create_directory(dir);
}

void write_file(const String &path, const std::string &content)
{
	// Atomic: an existing file is replaced only once the new one is complete. Throws SaveError on failure.
	write_file_atomically(path, content);
}

std::string today()
{
	std::time_t t = std::time(nullptr);
	char buf[32];
	std::tm tm_buf{};
#if defined(_WIN32)
	localtime_s(&tm_buf, &t);
#else
	localtime_r(&t, &tm_buf);
#endif
	std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm_buf);
	return buf;
}

std::string phon_version()
{
#if defined(PHON_VERSION_MAJOR) && defined(PHON_VERSION_MINOR) && defined(PHON_VERSION_MICRO)
	return std::to_string(PHON_VERSION_MAJOR) + "." + std::to_string(PHON_VERSION_MINOR) + "." +
	       std::to_string(PHON_VERSION_MICRO);
#else
	return "(development build)";
#endif
}

// Does Phonometrica (and hence the script) select a GAM's smoothing parameters
// by REML or ML (a marginal likelihood) rather than GCV/UBRE? Negative
// binomial, beta and Student t GAMs always do, with their extra parameter
// estimated jointly; otherwise only on request.
bool gam_reml(const Model &m)
{
	return m.method == Method::REML || m.method == Method::ML || m.family == "negbin" || m.family == "beta" ||
	       m.family == "student";
}

std::string method_label(const Model &m)
{
	if (m.has_smooth_terms())
	{
		std::string crit = m.method == Method::ML ? "ML" : gam_reml(m) ? "REML" : m.family == "gaussian" ? "GCV" : "UBRE";
		if (m.has_ar()) crit += ", AR(1) rho = " + fmt_num(m.ar.rho);
		return crit;
	}
	return m.method == Method::REML ? "REML" : "ML";
}

// ── Analysis-wide columns ────────────────────────────────────────────

// glmmTMB (checked on 1.1.13) cannot fit a random slope whose variable has a
// non-syntactic name: it stops with "fnames == names(mf) is not TRUE",
// although such names work in the fixed part and as grouping factors. mgcv
// (checked on 1.9-3) rejects a non-syntactic name anywhere in a formula with
// smooth terms (interpret.gam parses the names back with str2lang). Those
// variables get a syntactic alias, used for the variable everywhere in that
// model's R formula so that all its parts still refer to the same column.
// Aliases are chosen once for the whole export, so that a column has the same
// alias in every model.
void apply_aliases(Export &ex)
{
	std::set<std::string> taken;
	for (auto &c : ex.columns) taken.insert(c.name);
	for (auto &plan : ex.plans)
	{
		std::vector<std::string> need;
		if (plan.engine == Engine::GlmmTMB)
		{
			for (auto &rt : plan.formula.random)
				for (auto &t : rt.slopes)
					for (auto &v : t.variables) need.push_back(str(v));
		}
		else if (plan.engine == Engine::Gam)
		{
			for (auto &v : plan.vars) need.push_back(v.name);
		}
		for (auto &name : need)
		{
			Column *c = ex.column(name);
			if (!c || !c->alias.empty() || r_name(c->name) == c->name) continue;
			std::string a;
			for (unsigned char ch : c->name)
			{
				bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
				          ch == '.' || ch == '_';
				if (ok) a += static_cast<char>(ch);
				else if (a.empty() || a.back() != '_') a += '_';
			}
			if (a.empty() || !((a[0] >= 'a' && a[0] <= 'z') || (a[0] >= 'A' && a[0] <= 'Z'))) a = "x_" + a;
			std::string base = a;
			for (int k = 2; taken.count(a) || r_name(a) != a; k++) a = base + "_" + std::to_string(k);
			taken.insert(a);
			c->alias = a;
		}
	}

	// Rename aliased variables in each glmmTMB or mgcv model's R formula and names.
	for (auto &plan : ex.plans)
	{
		if (plan.engine != Engine::GlmmTMB && plan.engine != Engine::Gam) continue;
		bool changed = false;
		for (auto &v : plan.vars)
		{
			Column *c = ex.column(v.name);
			if (c && !c->alias.empty())
			{
				v.alias = c->alias;
				v.rname = c->alias;
				changed = true;
			}
		}
		if (!changed) continue;
		auto rename_one = [&](String &name) {
			if (auto *v = plan.var(str(name)); v && !v->alias.empty()) name = String(v->alias.c_str());
		};
		auto rename = [&](Array<FixedTerm> &terms) {
			for (auto &t : terms)
				for (auto &name : t.variables) rename_one(name);
		};
		plan.r_formula = plan.formula;
		rename(plan.r_formula.fixed);
		for (auto &rt : plan.r_formula.random) rename(rt.slopes);
		if (plan.engine == Engine::Gam)
		{
			rename_one(plan.r_formula.response);
			for (auto &st : plan.r_formula.smooth)
			{
				if (st.is_tensor())
					for (auto &name : st.margins) rename_one(name);
				else
					rename_one(st.variable);
				if (st.is_factor_smooth()) rename_one(st.factor);
				if (st.has_by()) rename_one(st.by);
			}
			if (plan.r_formula.has_offset()) rename_one(plan.r_formula.offset);
		}
		compute_names(plan);
	}

	// Knots of thin plate random smooths: the name under which R refers to
	// the covariate (a syntactic copy when another smooth uses the variable).
	for (auto &plan : ex.plans)
	{
		if (plan.tp_knots.empty()) continue;
		for (auto &tk : plan.tp_knots)
		{
			const VarDesc *x = plan.var(tk.var);
			tk.rname = x ? x->rname : r_name(tk.var);
			if (!tk.copy) continue;
			std::string a;
			for (unsigned char ch : (x && !x->alias.empty() ? x->alias : tk.var))
			{
				bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
				          ch == '.' || ch == '_';
				if (ok) a += static_cast<char>(ch);
				else if (a.empty() || a.back() != '_') a += '_';
			}
			if (a.empty() || !((a[0] >= 'a' && a[0] <= 'z') || (a[0] >= 'A' && a[0] <= 'Z'))) a = "x_" + a;
			a += "_tp";
			std::string base = a;
			for (int k = 2; plan.var(a) || ex.column(a) || r_name(a) != a; k++) a = base + std::to_string(k);
			tk.rname = a;
			for (auto &st : plan.r_formula.smooth)
			{
				const intptr_t si = &st - &plan.r_formula.smooth[0];
				if (si < plan.formula.smooth.size() && plan.formula.smooth[si].is_factor_smooth() &&
				    plan.formula.smooth[si].fs_basis() == "tp" && str(plan.formula.smooth[si].variable) == tk.var)
					st.variable = String(a.c_str());
			}
		}
		compute_names(plan);
	}
}

// The file of the knots of a thin plate random smooth (see Plan::TpKnots).
std::string tp_knots_file(const std::string &id, size_t j)
{
	return "knots_" + id + "_" + std::to_string(j + 1) + ".txt";
}

// Build the analysis-wide view: columns, union of rows, levels. A model whose
// rows could not be reproduced by complete.cases() on the union is skipped.
void build_columns(Export &ex, const DataTable &data, const ExportROptions &opts)
{
	// A model's rows in R are complete.cases() of its columns over the union of
	// rows. Phonometrica took the complete cases over the whole table, so the
	// two agree unless the data changed after the fit; check it, model by model.
	std::set<intptr_t> all;
	for (auto &p : ex.plans) all.insert(p.model->source_rows.begin(), p.model->source_rows.end());
	for (size_t k = 0; k < ex.plans.size();)
	{
		const Plan &p = ex.plans[k];
		intptr_t complete = 0;
		for (intptr_t r : all)
		{
			bool ok = true;
			for (auto &v : p.vars)
				if (is_missing_cell(data.get_cell(r, v.col))) { ok = false; break; }
			complete += ok;
		}
		if (complete != p.model->nobs)
		{
			ex.skip(ex.labels[k], "The rows this model was fitted on no longer match the data " +
			                      std::string("(") + fmt_int(complete) + " complete rows for n = " +
			                      fmt_int(p.model->nobs) + ")." + stale_data_hint, p.model->is_bayesian());
			ex.plans.erase(ex.plans.begin() + k);
			ex.ids.erase(ex.ids.begin() + k);
			ex.labels.erase(ex.labels.begin() + k);
			if (ex.plans.empty()) return;
			// The union may have shrunk: start over.
			all.clear();
			for (auto &q : ex.plans) all.insert(q.model->source_rows.begin(), q.model->source_rows.end());
			k = 0;
			continue;
		}
		k++;
	}
	ex.rows.assign(all.begin(), all.end());

	for (auto &p : ex.plans)
	{
		for (auto &v : p.vars)
		{
			Column *c = ex.column(v.name);
			if (!c)
			{
				ex.columns.push_back(Column{});
				c = &ex.columns.back();
				c->name = v.name;
				c->col = v.col;
			}
			(v.numeric ? c->any_numeric : c->any_categorical) = true;
		}
	}

	// Levels over the union of rows, with the user's reference level first and
	// the rest sorted bytewise -- the order fitting.cpp uses. After
	// droplevels() on a model's rows this is exactly that model's level order.
	for (auto &c : ex.columns)
	{
		if (!c.text()) continue;
		std::set<std::string> seen;
		for (intptr_t r : ex.rows)
		{
			String cell = data.get_cell(r, c.col);
			if (!is_missing_cell(cell)) seen.insert(str(cell));
		}
		std::string ref;
		auto it = opts.reference_levels.find(String(c.name.c_str()));
		if (it != opts.reference_levels.end()) ref = str(it->second);
		if (!ref.empty() && seen.count(ref)) c.levels.push_back(ref);
		for (auto &l : seen)
			if (l != ref || ref.empty()) c.levels.push_back(l);
	}
	apply_aliases(ex);
}


// ── data.csv ─────────────────────────────────────────────────────────

std::string make_data_csv(const Export &ex, const DataTable &data)
{
	std::string out;
	for (size_t j = 0; j < ex.columns.size(); j++)
	{
		if (j) out += ',';
		out += csv_text(ex.columns[j].name);
	}
	out += '\n';
	for (intptr_t r : ex.rows)
	{
		for (size_t j = 0; j < ex.columns.size(); j++)
		{
			if (j) out += ',';
			const auto &c = ex.columns[j];
			String cell = data.get_cell(r, c.col);
			if (is_missing_cell(cell))
				out += "NA";   // unquoted, so read.csv always reads it as missing
			else if (c.text())
				out += csv_text(str(cell));
			else
			{
				double x;
				out += read_number(data, r, c.col, &x) ? fmt_num(x) : "NA";
			}
		}
		out += '\n';
	}
	return out;
}


// ── phonometrica_estimates.csv ───────────────────────────────────────

struct EstRow
{
	std::string block, term, key, quantity;
	double value;
};

std::vector<EstRow> make_estimates(const Plan &plan)
{
	const Model &m = *plan.model;
	std::vector<EstRow> rows;
	for (size_t i = 0; i < plan.fixed.size(); i++)
	{
		auto key = canon_key(plan.fixed[i].r);
		rows.push_back({"fixed", plan.fixed[i].phon, key, "estimate", m.beta[i]});
		rows.push_back({"fixed", plan.fixed[i].phon, key, "se", m.se[i]});
		// Gaussian mixed models: the Satterthwaite df of the t test (lmerTest's in R).
		if (m.is_gaussian() && m.has_random_effects() && (intptr_t) i < m.coef_df.size())
			rows.push_back({"fixed", plan.fixed[i].phon, key, "df", m.coef_df[i]});
	}
	for (size_t k = 0; k < plan.re_terms.size(); k++)
	{
		const auto &grp = m.random_effects[k];
		for (size_t t = 0; t < plan.re_terms[k].size(); t++)
		{
			std::string term = "sd(" + plan.re_terms[k][t].phon + "|" + plan.re_labels[k] + ")";
			std::string key = "re" + std::to_string(k + 1) + "|" + canon_key(plan.re_terms[k][t].r);
			rows.push_back({"varcomp", term, key, "sd", std::sqrt(grp.variance[t])});
		}
	}
	// One log10(λ) per penalty: a te() term has one per margin, keyed
	// "<label>#sp2", "#sp3", ... after the first (as .smooths() in fit.R).
	for (size_t i = 0; i < plan.smooths.size(); i++)
	{
		const auto &sm = plan.smooths[i];
		rows.push_back({"smooth", sm.phon, sm.r, "edf", m.smooth_terms[i].edf});
		intptr_t off = m.smooth_lambda_offset((intptr_t) i);
		for (intptr_t j = 0; j < m.smooth_terms[i].n_penalties; j++)
		{
			std::string suffix = j == 0 ? "" : "#sp" + std::to_string(j + 1);
			double v = m.smooth_log_lambda[off + j];
			// A random smooth: the ridges of its two straight-line directions in
			// increasing order, as .smooths() in fit.R gives them (which of the two
			// mgcv lists first depends on the rounding of two zero eigenvalues).
			if (m.smooth_terms[i].is_factor_smooth() && m.smooth_terms[i].n_penalties == 3 && j >= 1)
			{
				double a = m.smooth_log_lambda[off + 1], b = m.smooth_log_lambda[off + 2];
				v = (j == 1) ? std::min(a, b) : std::max(a, b);
			}
			rows.push_back({"smooth", sm.phon + suffix, sm.r + suffix, "log10_sp", v});
		}
	}
	if (m.family == "gaussian")
		rows.push_back({"dispersion", "sd(residual)", "dispersion", "sigma", m.rse});
	else if (m.family == "negbin")
		rows.push_back({"dispersion", "theta", "dispersion", "theta", m.theta});
	else if (m.family == "beta")
		rows.push_back({"dispersion", "phi", "dispersion", "phi", m.phi});
	else if (m.family == "student")
	{
		rows.push_back({"dispersion", "sigma (scale)", "dispersion", "sigma", m.sigma});
		rows.push_back({"dispersion", "nu (df)", "dispersion", "nu", m.nu});
	}
	rows.push_back({"fit", "n", "fit", "nobs", static_cast<double>(m.nobs)});
	rows.push_back({"fit", "log-likelihood", "fit", "loglik", m.loglik});
	// The AIC and BIC of a REML or ML fit count the EDF corrected for the
	// uncertainty of the smoothing parameters (Wood, Pya & Saefken 2016), as
	// gam() does. bam(), used with AR(1) residuals, leaves a part of the
	// correction out: they are not comparable.
	if (plan.engine != Engine::Gam || !gam_reml(m) || !m.has_ar())
	{
		rows.push_back({"fit", "AIC", "fit", "aic", m.aic});
		rows.push_back({"fit", "BIC", "fit", "bic", m.bic});
	}
	return rows;
}

std::string make_estimates_csv(const Export &ex)
{
	std::string out = "\"model\",\"block\",\"term\",\"key\",\"quantity\",\"value\"\n";
	for (size_t k = 0; k < ex.plans.size(); k++)
		for (auto &r : make_estimates(ex.plans[k]))
			out += csv_text(ex.ids[k]) + "," + csv_text(r.block) + "," + csv_text(r.term) + "," + csv_text(r.key) +
			       "," + csv_text(r.quantity) + "," + fmt_num(r.value) + "\n";
	return out;
}


// ── fit.R ────────────────────────────────────────────────────────────

std::string r_char_vector(const std::vector<std::string> &items, size_t indent)
{
	// c("a", "b", ...) wrapped at ~100 columns; `indent` is the column at which "c(" starts.
	std::string out = "c(";
	size_t col = indent + 2;
	for (size_t i = 0; i < items.size(); i++)
	{
		std::string lit = r_string(items[i]);
		if (i)
		{
			out += ",";
			col += 1;
			if (col + lit.size() + 1 > 100)
			{
				out += "\n" + std::string(indent + 2, ' ');
				col = indent + 2;
			}
			else
			{
				out += " ";
				col += 1;
			}
		}
		out += lit;
		col += lit.size();
	}
	out += ")";
	return out;
}

std::string col_ref(const std::string &df, const std::string &name)
{
	return df + "[[" + r_string(name) + "]]";
}

// df[["x"]] <- factor(df[["x"]], levels = c(...)), on one line if it fits.
std::string factor_line(const std::string &df, const std::string &name, const std::vector<std::string> &levels)
{
	std::string head = col_ref(df, name) + " <- factor(" + col_ref(df, name) + ", levels = ";
	std::string one = head + r_char_vector(levels, head.size()) + ")";
	if (one.size() <= 100 && one.find('\n') == std::string::npos) return one + "\n";
	return col_ref(df, name) + " <- factor(" + col_ref(df, name) + ",\n    levels = " + r_char_vector(levels, 13) +
	       ")\n";
}

std::string rule(const std::string &title)
{
	std::string line = "# ── " + title + " ";
	// Pad with box-drawing characters (3 bytes each in UTF-8) to ~78 columns.
	size_t visible = 5 + title.size();
	for (size_t i = visible; i < 78; i++) line += "─";
	return line + "\n";
}

std::string engine_name(const Model &m, Engine e)
{
	switch (e)
	{
		case Engine::Lm: return "lm()";
		case Engine::Glm: return "glm()";
		case Engine::GlmmTMB: return "glmmTMB()";
		case Engine::Gam: return m.has_ar() ? "mgcv::bam()" : "mgcv::gam()";
	}
	return "";
}

std::string one_line(std::string s)
{
	for (auto &c : s)
		if (c == '\n' || c == '\r') c = ' ';
	return s;
}

// See export_r_internal.hpp.
std::string make_knots_block(const Export &ex, size_t k, const std::string &df, std::string &knots_arg)
{
	const Plan &plan = ex.plans[k];
	const std::string idx = ex.ids[k].substr(1);
	std::string out;
	for (size_t j = 0; j < plan.tp_knots.size(); j++)
	{
		const auto &tk = plan.tp_knots[j];
		const std::string kv = ".knots" + idx + "_" + std::to_string(j + 1);
		if (j == 0)
		{
			out += "# The covariate of a thin plate random smooth (bs = \"fs\", m = 1) has more than 2,000\n";
			out += "# distinct values: Phonometrica built the basis on 2,000 of them, chosen by rank, where\n";
			out += "# mgcv would draw them at random. They are passed to mgcv as knots, so that both\n";
			out += "# programs build the same basis.\n";
		}
		out += kv + " <- scan(\"" + tp_knots_file(ex.ids[k], j) + "\", quiet = TRUE)\n";
		if (tk.copy)
		{
			out += "# (Another smooth of '" + tk.var + "' keeps its own knots: the random smooth uses a copy.)\n";
			out += col_ref(df, tk.rname) + " <- " + col_ref(df, tk.var) + "\n";
		}
		knots_arg += std::string(knots_arg.empty() ? "" : ", ") + tk.rname + " = " + kv;
	}
	return out;
}

// See export_r_internal.hpp.
std::string treatment_contrasts_comment(const Export &ex)
{
	for (auto &p : ex.plans)
		for (auto &v : p.vars)
			if (v.sum_contrasts)
				return "# Treatment contrasts by default, as in Phonometrica, whatever your .Rprofile says (factors\n"
				       "# with sum contrasts are given their contrast matrix below).\n";
	return "# Treatment contrasts, as in Phonometrica, whatever your .Rprofile says.\n";
}

// See export_r_internal.hpp.
std::string make_rows_block(const Export &ex, size_t k)
{
	const Plan &plan = ex.plans[k];
	const Model &m = *plan.model;
	const std::string df = "d" + ex.ids[k].substr(1);
	std::string out;

	// Rows: complete cases of this model's columns, as in Phonometrica.
	std::vector<std::string> cols;
	for (auto &v : plan.vars) cols.push_back(v.name);
	{
		std::string head = df + " <- droplevels(d[complete.cases(d[";
		out += "# This model's rows: the complete cases of its own columns (as in Phonometrica),\n";
		out += "# with levels that do not occur in them dropped.\n";
		out += head + r_char_vector(cols, head.size()) + "]), ])\n";
		out += "stopifnot(nrow(" + df + ") == " + fmt_int(m.nobs) + ")\n";
	}

	// Columns whose type differs between models.
	for (auto &v : plan.vars)
	{
		const Column *c = const_cast<Export &>(ex).column(v.name);
		if (!c || !c->mixed()) continue;
		if (v.numeric)
			out += col_ref(df, v.name) + " <- as.numeric(as.character(" + col_ref(df, v.name) +
			       "))   # numeric in this model\n";
		else
			out += "# '" + v.name + "' is categorical in this model.\n" +
			       col_ref(df, v.name) + " <- droplevels(factor(" + col_ref(df, v.name) + ", levels = " +
			       r_char_vector(c->levels, 0) + "))\n";
	}

	// Sum contrasts. The matrix is written out, because contr.sum() leaves out the last level, whereas
	// Phonometrica leaves out the reference level, which comes first.
	bool sum_comment = false;
	for (auto &v : plan.vars)
	{
		if (!v.sum_contrasts || v.levels.size() < 2) continue;
		if (!sum_comment)
		{
			out += "# Sum contrasts, as in Phonometrica: each column is a level, with -1 for the reference level, so\n";
			out += "# that a coefficient is the deviation of a level from the unweighted mean of the levels.\n";
			sum_comment = true;
		}
		std::vector<std::string> names;
		for (size_t j = 1; j < v.levels.size(); j++) names.push_back(sum_contrast_column(v.levels[j]));
		const std::string n = std::to_string(v.levels.size() - 1);
		const std::string head = "    dimnames = list(levels(" + col_ref(df, v.name) + "), ";
		out += "contrasts(" + col_ref(df, v.name) + ") <- matrix(rbind(-1, diag(" + n + ")), ncol = " + n + ",\n" + head +
		       r_char_vector(names, head.size()) + "))\n";
	}

	// Aliases for non-syntactic random-slope names.
	std::string aliases;
	for (auto &v : plan.vars)
		if (!v.alias.empty()) aliases += col_ref(df, v.alias) + " <- " + col_ref(df, v.name) + "\n";
	if (!aliases.empty())
	{
		if (ex.is_bayesian(k))
		{
			// fit_bayes.R fits nothing in R: its formulas only go to model.matrix().
			out += "# model.matrix() builds the design columns from a formula. A column whose name is not\n";
			out += "# a syntactic R name is copied under a syntactic name, so that it can be built.\n";
		}
		else if (plan.engine == Engine::Gam)
		{
			out += "# mgcv cannot read a formula with smooth terms that refers to a column whose name\n";
			out += "# is not a syntactic R name, so the formula uses a copy under a syntactic name.\n";
		}
		else
		{
			out += "# glmmTMB cannot fit a random slope on a column whose name is not a syntactic R\n";
			out += "# name (it stops with \"fnames == names(mf) is not TRUE\"), so the formula uses a\n";
			out += "# copy under a syntactic name.\n";
		}
		out += aliases;
	}
	return out;
}

// See export_r_internal.hpp.
std::string make_ordered_by_block(const Plan &plan, const std::string &df)
{
	std::string out;
	for (auto &o : plan.ordered_by)
	{
		out += "# Difference smooths: another smooth of the same variable comes first, so Phonometrica builds\n";
		out += "# s(..., by = " + o.by + ") for every level of '" + o.by + "' but its reference level, as mgcv does for an\n";
		out += "# ordered factor.\n";
		{
			std::string head = col_ref(df, o.rname) + " <- factor(" + col_ref(df, o.by) + ", levels = ";
			out += head + r_char_vector(o.levels, head.size()) + ", ordered = TRUE)\n";
		}
		out += "contrasts(" + col_ref(df, o.rname) + ") <- \"contr.treatment\"\n";
	}
	return out;
}

// The block of fit.R for one model.
std::string make_model_block(const Export &ex, size_t k, const ExportROptions &opts)
{
	const Plan &plan = ex.plans[k];
	const Model &m = *plan.model;
	const Formula &f = plan.formula;
	const bool mixed = m.has_random_effects();
	const std::string idx = ex.ids[k].substr(1);   // "3" from "m3"
	const std::string df = "d" + idx, mod = "m" + idx;
	const std::string resp = str(f.response);
	std::string out;

	const std::string title = "Model " + idx;
	out += "\n\n" + rule(ex.labels[k] == title ? title : title + ": " + ex.labels[k]);
	out += "# Phonometrica formula: " + str(m.formula) + "\n";
	out += "# Family: " + str(m.family) + " (" + plan.fam->link + ")   Method: " + method_label(m) +
	       "   n = " + fmt_int(m.nobs) + "\n\n";

	out += make_rows_block(ex, k);
	for (auto &st : plan.formula.smooth)
	{
		if (st.is_factor_smooth() && st.fs_version() == "tp1")
		{
			out += "# Random smooths: m = 1 is written out (Phonometrica's s(x, g, bs=fs)); mgcv's own default, m = 2,\n";
			out += "# is not used: its fit depends on the order of the rows.\n";
			break;
		}
	}
	std::string knots_arg;
	out += make_knots_block(ex, k, df, knots_arg);
	if (!knots_arg.empty()) out += "\n";

	out += make_ordered_by_block(plan, df);
	out += "\n";

	std::string r_formula = str(plan.r_formula.to_r_string());
	const bool compare = opts.include_comparison;
	std::string beta_e, se_e, sd_e = "numeric(0)", disp_e = "numeric(0)", fit_e, conv_e, tol_e, smooth_e, df_e;

	if (plan.student_scaled)
	{
		std::string z_formula = r_formula;
		z_formula = ".y_z" + z_formula.substr(z_formula.find(" ~ "));
		if (f.has_offset())
		{
			std::string off = "offset(" + r_name(str(f.offset)) + ")";
			auto pos = z_formula.rfind(off);
			if (pos != std::string::npos) z_formula.replace(pos, off.size(), "offset(.offset_z)");
		}
		out += "# glmmTMB's t_family does not converge on a Hz-scale response: free estimation of\n";
		out += "# nu is badly conditioned and diverges (nu -> 1e20 and beyond). Student t is a\n";
		out += "# location-scale family, so fitting on a standardized response and transforming\n";
		out += "# back is exact. nu is invariant under this transform.\n";
		if (f.intercept)
			out += ".m <- mean(" + col_ref(df, resp) + "); .s <- sd(" + col_ref(df, resp) + ")\n";
		else
			out += "# No intercept: scale only, since a shift could not be absorbed.\n"
			       ".m <- 0; .s <- sd(" + col_ref(df, resp) + ")\n";
		out += df + "$.y_z <- (" + col_ref(df, resp) + " - .m) / .s\n";
		if (f.has_offset()) out += df + "$.offset_z <- " + col_ref(df, str(f.offset)) + " / .s\n";
		out += mod + " <- glmmTMB(" + z_formula + ",\n";
		out += std::string(mod.size() + 12, ' ') + "data = " + df + ", family = " + plan.fam->glmmtmb +
		       ", REML = FALSE)\n";
		out += "print(summary(" + mod + "))\n\n";
		out += "# Back-transform to the response scale.\n";
		out += ".beta <- fixef(" + mod + ")$cond * .s\n";
		if (f.intercept) out += ".beta[\"(Intercept)\"] <- .beta[\"(Intercept)\"] + .m\n";
		out += ".se <- sqrt(diag(vcov(" + mod + ")$cond)) * .s\n";
		out += ".sigma <- sigma(" + mod + ") * .s\n";
		out += ".nu <- unname(glmmTMB::family_params(" + mod + "))[1]        # invariant\n";
		out += ".loglik <- as.numeric(logLik(" + mod + ")) - nobs(" + mod + ") * log(.s)   # Jacobian\n";
		out += "cat(\"\\nOn the response scale:\\n\")\n";
		out += "print(cbind(estimate = .beta, se = .se))\n";
		out += "cat(sprintf(\"sigma = %g   nu = %g   log-likelihood = %g\\n\", .sigma, .nu, .loglik))\n";
		beta_e = ".beta";
		se_e = ".se";
		disp_e = "c(sigma = .sigma, nu = .nu)";
		fit_e = "c(nobs = nobs(" + mod + "), loglik = .loglik, aic = AIC(" + mod + ") + 2 * nobs(" + mod +
		        ") * log(.s),\n              bic = BIC(" + mod + ") + 2 * nobs(" + mod + ") * log(.s))";
	}
	else if (plan.engine == Engine::Gam)
	{
		const bool reml = gam_reml(m);
		const std::string sum = "s" + idx;
		if (reml && m.method != Method::REML && m.method != Method::ML)
			out += "# Phonometrica always selects the smoothing parameters of a " + str(m.family) +
			       " GAM by REML,\n# estimating the family's extra parameter jointly, as mgcv does.\n";
		else if (!reml)
			out += std::string("# method = \"GCV.Cp\" is GCV for a Gaussian model and UBRE (Mallows' Cp) for a\n") +
			       "# family with a known scale, as in Phonometrica.\n";
		// Satterthwaite's df (audit A4-F12): mgcv has none; the comparison
		// covers estimates and standard errors, not p-values or df.
		if (m.has_gam_satterthwaite())
			out += std::string("# Phonometrica tests the parametric terms of this model (Gaussian, REML, with a random\n") +
			       "# term) on Satterthwaite's degrees of freedom, as lmerTest does for mixed models;\n"
			       "# summary.gam() uses t on n - EDF, so its p-values of these terms are smaller. Only the\n"
			       "# estimates and standard errors are compared below.\n";
		// AR(1) residuals: mgcv::bam(rho, AR.start), on rows in Phonometrica's order.
		std::string ar_args, ll_fix;
		if (m.has_ar())
		{
			const std::string start = ".ar_start" + idx;
			out += "# AR(1) residuals: mgcv::bam() with rho and AR.start (discrete = FALSE: the same\n";
			out += "# fit as gam() on the AR-transformed data). Within each series, the residuals\n";
			out += "# follow an AR(1) process with coefficient rho.\n";
			if (m.method == Method::ML)
				out += "# bam()'s method = \"ML\" maximizes an approximation of the likelihood on its QR-reduced\n"
				       "# data that differs slightly from gam()'s, which Phonometrica follows (with bam()'s\n"
				       "# AR(1) correction): expect small differences in the smoothing parameters and the score.\n";
			if (m.ar.estimate)
				out += std::string("# rho was estimated by Phonometrica (profile ") + (m.method == Method::ML ? "ML" : "REML") +
				       "); mgcv takes it as given, so the\n"
				       "# comparison adds one parameter to mgcv's AIC and BIC, as Phonometrica counts it.\n";
			if (!m.ar.time.empty())
			{
				out += "# Phonometrica sorted the rows by series (in order of first appearance) and time.\n";
				out += df + " <- " + df + "[order(match(" + col_ref(df, str(m.ar.series)) + ", unique(" +
				       col_ref(df, str(m.ar.series)) + ")), " + col_ref(df, str(m.ar.time)) + "), ]\n";
			}
			if (!m.ar.start.empty())
			{
				const std::string c = col_ref(df, str(m.ar.start));
				out += "# AR.start: TRUE on the first row of each series, read as Phonometrica does.\n";
				out += start + " <- if (is.numeric(" + c + ")) " + c + " != 0 else\n";
				out += "    tolower(as.character(" + c + ")) %in% c(\"true\", \"t\", \"yes\")\n";
			}
			else if (!m.ar.series.empty())
			{
				const std::string c = col_ref(df, str(m.ar.series));
				out += "# AR.start: TRUE wherever the series id changes.\n";
				out += start + " <- c(TRUE, as.character(" + c + ")[-1] != as.character(" + c + ")[-nrow(" + df +
				       ")])\n";
			}
			else if (m.ar.table_series)
			{
				// One series per concordance match: the matches are not a column of
				// data.csv, so write where each series starts (rows are in data order).
				std::vector<std::string> pos;
				for (auto i : m.ar_starts) pos.push_back(fmt_int(i + 1));
				out += "# AR.start: one series per concordance match, starting at these rows.\n";
				std::string head = start + " <- seq_len(nrow(" + df + ")) %in% c(";
				out += head;
				size_t col = head.size();
				for (size_t i = 0; i < pos.size(); i++)
				{
					if (i) { out += ","; col++; }
					if (col + pos[i].size() + 1 > 100) { out += "\n    "; col = 4; }
					else if (i) { out += " "; col++; }
					out += pos[i];
					col += pos[i].size();
				}
				out += ")\n";
			}
			if (!m.ar.start.empty() || !m.ar.series.empty() || m.ar.table_series)
			{
				out += start + "[1] <- TRUE\n";
				out += "stopifnot(sum(" + start + ") == " + fmt_int((intptr_t) std::max<size_t>(1, m.ar_starts.size())) +
				       ")   # number of series\n";
				ar_args = ", rho = " + fmt_num(m.ar.rho) + ", AR.start = " + start;
			}
			else
			{
				out += "# No series column: all the rows form one series, in data order.\n";
				out += "# Without AR.start, mgcv's logLik() counts the log-determinant of the AR(1)\n";
				out += "# transform over n rows instead of n - 1 (the first row is not transformed);\n";
				out += "# the comparison removes that extra -log(1 - rho^2)/2.\n";
				ar_args = ", rho = " + fmt_num(m.ar.rho);
				ll_fix = " - log(1/sqrt(1 - " + fmt_num(m.ar.rho) + "^2))";
			}
			ar_args += ",\n" + std::string(mod.size() + 8, ' ') + "discrete = FALSE";
		}
		// The correction of the EDF depends on where gam() stops on the way to an infinite smoothing parameter: by 0.3
		// parameters for the model of the self-test, whose BIC then differs by 2.3 with the default tolerance.
		// Not below 1e-8: gam() lowers epsilon to conv.tol / 100, and 1e-11 is under the rounding noise of the penalized
		// deviance when a smoothing parameter is infinite, so that converged is FALSE on some machines.
		if (reml && !m.has_ar() && std::any_of(m.smooth_log_lambda.begin(), m.smooth_log_lambda.end(), [](double v) { return v > 8; }))
		{
			out += "# A smoothing parameter is infinite in Phonometrica (e.g. a smooth that is a straight\n";
			out += "# line). With its default tolerance, gam() stops earlier, which changes AIC and BIC.\n";
			ar_args += ",\n" + std::string(mod.size() + 8, ' ') + "control = gam.control(epsilon = 1e-10, newton = list(conv.tol = 1e-8))";
		}
		out += mod + " <- " + (m.has_ar() ? "bam(" : "gam(") + r_formula + ",\n";
		if (!knots_arg.empty()) ar_args += ",\n" + std::string(mod.size() + 8, ' ') + "knots = list(" + knots_arg + ")";
		out += std::string(mod.size() + 8, ' ') + "data = " + df + ", family = " + plan.fam->mgcv +
		       ", method = " + (m.method == Method::ML ? "\"ML\"" : reml ? "\"REML\"" : "\"GCV.Cp\"") + ar_args + ")\n";
		out += sum + " <- summary(" + mod + ")\n";
		out += "print(" + sum + ")\n";
		out += "print(logLik(" + mod + "))\n";
		beta_e = "setNames(" + sum + "$p.table[, \"Estimate\"], rownames(" + sum + "$p.table))";
		se_e = "setNames(" + sum + "$p.table[, \"Std. Error\"], rownames(" + sum + "$p.table))";
		if (m.family == "gaussian") disp_e = "c(sigma = sqrt(" + mod + "$sig2))";
		else if (m.family == "negbin") disp_e = "c(theta = " + mod + "$family$getTheta(TRUE))";
		else if (m.family == "beta") disp_e = "c(phi = " + mod + "$family$getTheta(TRUE))";
		else if (m.family == "student")
			disp_e = "setNames(" + mod + "$family$getTheta(TRUE)[c(2, 1)], c(\"sigma\", \"nu\"))";
		fit_e = "c(nobs = length(" + mod + "$y), loglik = as.numeric(logLik(" + mod + "))" + ll_fix;
		if (!reml || !m.has_ar())   // as in the table of the estimates
		{
			std::string ic_fix = ll_fix.empty() ? "" : " + 2 * log(1/sqrt(1 - " + fmt_num(m.ar.rho) + "^2))";
			// An estimated rho is one more parameter in Phonometrica's AIC and BIC
			// (audit A4-F9); bam() is given rho and does not count it.
			const std::string aic_rho = (m.has_ar() && m.ar.estimate) ? " + 2" : "";
			const std::string bic_rho = (m.has_ar() && m.ar.estimate) ? " + log(length(" + mod + "$y))" : "";
			fit_e += ", aic = AIC(" + mod + ")" + ic_fix + aic_rho + ", bic = BIC(" + mod + ")" + ic_fix + bic_rho;
		}
		fit_e += ")";
		smooth_e = ".smooths(" + mod + ")";
	}
	else if (plan.engine == Engine::Lm)
	{
		out += mod + " <- lm(" + r_formula + ", data = " + df + ")\n";
		out += "print(summary(" + mod + "))\n";
		out += "print(logLik(" + mod + "))   # ML log-likelihood, as reported by Phonometrica\n";
		beta_e = "coef(summary(" + mod + "))[, \"Estimate\"]";
		se_e = "coef(summary(" + mod + "))[, \"Std. Error\"]";
		disp_e = "c(sigma = summary(" + mod + ")$sigma)";
	}
	else if (plan.engine == Engine::Glm)
	{
		out += mod + " <- glm(" + r_formula + ",\n";
		out += std::string(mod.size() + 8, ' ') + "data = " + df + ", family = " + plan.fam->glm + ")\n";
		out += "print(summary(" + mod + "))\n";
		out += "print(logLik(" + mod + "))\n";
		beta_e = "coef(summary(" + mod + "))[, \"Estimate\"]";
		se_e = "coef(summary(" + mod + "))[, \"Std. Error\"]";
	}
	else
	{
		out += mod + " <- glmmTMB(" + r_formula + ",\n";
		out += std::string(mod.size() + 12, ' ') + "data = " + df + ", family = " + plan.fam->glmmtmb +
		       ", REML = " + (m.method == Method::REML ? "TRUE" : "FALSE") + ")\n";
		out += "print(summary(" + mod + "))\n";
		beta_e = "fixef(" + mod + ")$cond";
		se_e = "sqrt(diag(vcov(" + mod + ")$cond))";
		if (mixed && m.family == "gaussian")
		{
			// Phonometrica's tests of a Gaussian mixed model: t on Satterthwaite's df.
			const std::string tmod = mod + "_t";
			out += "# Phonometrica tests the fixed effects of a Gaussian mixed model with t tests on\n";
			out += "# Satterthwaite's degrees of freedom, as lmerTest does (glmmTMB's summary above uses\n";
			out += "# z tests). The same model fitted by lme4 with lmerTest gives those tests:\n";
			out += "if (requireNamespace(\"lmerTest\", quietly = TRUE)) {\n";
			out += "    " + tmod + " <- lmerTest::lmer(" + r_formula + ", data = " + df + ", REML = " +
			       (m.method == Method::REML ? "TRUE" : "FALSE") + ")\n";
			out += "    print(coef(summary(" + tmod + ")))\n";
			out += "    .df" + idx + " <- coef(summary(" + tmod + "))[, \"df\"]\n";
			out += "} else {\n";
			out += "    message(\"Install lmerTest to compare the degrees of freedom of the t tests.\")\n";
			out += "    .df" + idx + " <- NULL\n";
			out += "}\n";
			df_e = ".df" + idx;
		}
		if (m.family == "gaussian") disp_e = "c(sigma = sigma(" + mod + "))";
		else if (m.family == "negbin") disp_e = "c(theta = sigma(" + mod + "))";
		else if (m.family == "beta") disp_e = "c(phi = sigma(" + mod + "))";
	}

	if (!compare) return out;

	if (fit_e.empty())
		fit_e = "c(nobs = nobs(" + mod + "), loglik = as.numeric(logLik(" + mod + ")), aic = AIC(" + mod +
		        "), bic = BIC(" + mod + "))";
	if (mixed) sd_e = ".sds(" + mod + (plan.student_scaled ? ", .s" : "") + ")";
	switch (plan.engine)
	{
		case Engine::Lm: conv_e = "TRUE"; tol_e = ".tol_exact"; break;
		case Engine::Glm: conv_e = "isTRUE(" + mod + "$converged)"; tol_e = ".tol_exact"; break;
		case Engine::GlmmTMB:
			conv_e = "isTRUE(" + mod + "$fit$convergence == 0) && isTRUE(" + mod + "$sdr$pdHess)";
			tol_e = mixed ? ".tol_mixed" : ".tol_laplace";
			break;
		case Engine::Gam:
			conv_e = ".gam_converged(" + mod + ")";
			tol_e = ".tol_gam";
			break;
	}
	std::string note = "NULL";
	if (!m.well_identified)
		note = r_string(one_line(m.fit_warning.empty() ? std::string("the model is weakly identified by the data")
		                                               : str(m.fit_warning)));

	out += "\ncmp" + idx + " <- .compare(" + r_string(ex.ids[k]) + ", " + r_string(ex.labels[k]) + ",\n";
	out += "    beta = " + beta_e + ",\n";
	out += "    se = " + se_e + ",\n";
	out += "    sd = " + sd_e + ",\n";
	out += "    disp = " + disp_e + ",\n";
	out += "    fit = " + fit_e + ",\n";
	if (!smooth_e.empty()) out += "    smooth = " + smooth_e + ",\n";
	if (!df_e.empty()) out += "    df = " + df_e + ",\n";
	out += "    tol = " + tol_e + ", converged = " + conv_e + ",\n";
	out += "    weak = " + note + ")\n";
	return out;
}

// See export_r_internal.hpp.
std::string make_data_section(const Export &ex)
{
	std::string out;
	out += "\n" + rule("Data");
	out += "# Every row used by at least one model, and every column used by at least one\n";
	out += "# model. check.names = FALSE keeps column names that are not syntactic R names, and\n";
	out += "# colClasses stops read.csv from guessing types (a categorical code such as \"01\"\n";
	out += "# must stay a string).\n";
	{
		// colClasses = c("a" = "numeric", ...), wrapped at ~100 columns.
		const std::string head = "              colClasses = c(";
		std::string named = head;
		size_t col = head.size();
		for (size_t j = 0; j < ex.columns.size(); j++)
		{
			std::string item = r_string(ex.columns[j].name) + " = " +
			                   r_string(ex.columns[j].text() ? "character" : "numeric");
			if (j)
			{
				named += ",";
				if (col + item.size() + 2 > 100)
				{
					named += "\n" + std::string(head.size(), ' ');
					col = head.size();
				}
				else
				{
					named += " ";
					col += 2;
				}
			}
			named += item;
			col += item.size();
		}
		out += "d <- read.csv(\"data.csv\", check.names = FALSE, fileEncoding = \"UTF-8\",\n";
		out += named + "))\n\n";
	}
	{
		std::string lines;
		for (auto &c : ex.columns)
			if (c.text() && !c.mixed()) lines += factor_line("d", c.name, c.levels);
		if (!lines.empty())
		{
			out += "# Factor levels in Phonometrica's order: a level chosen as reference comes first, the\n";
			out += "# others follow in alphabetical (byte) order. For a binary response, the second\n";
			out += "# level is coded 1.\n";
			out += lines;
		}
	}
	return out;
}

std::string make_fit_r(const Export &ex, const ExportROptions &opts)
{
	std::string out;

	// ── Header ───────────────────────────────────────────────────────
	out += "# Generated by Phonometrica " + phon_version() + " on " + today() + "\n";
	if (!opts.analysis_path.empty()) out += "# Analysis: " + str(opts.analysis_path) + "\n";
	out += "#\n# Models in this script:\n";
	for (size_t k = 0; k < ex.plans.size(); k++)
		out += "#   " + (ex.labels[k] == "Model " + ex.ids[k].substr(1) ? ex.labels[k] : ex.ids[k].substr(1) + ". " + ex.labels[k]) +
		       ": " + str(ex.plans[k].model->formula) + " [" +
		       str(ex.plans[k].model->family) + ", " + engine_name(*ex.plans[k].model, ex.plans[k].engine) + "]\n";
	if (!ex.skipped.empty())
	{
		out += "#\n# Not exported:\n";
		for (auto &s : ex.skipped) out += "#   " + s.first + ": " + one_line(s.second) + "\n";
	}
	out += "#\n";
	out += "# Run this script from its own folder (in RStudio: Session > Set Working Directory >\n";
	out += "# To Source File Location), e.g. with source(\"fit.R\") or Rscript fit.R. Each model\n";
	out += "# has its own block below, which can be copied and run on its own after the\n";
	out += "# \"Data\" section. See README.txt for what the comparison means.\n\n";

	out += treatment_contrasts_comment(ex);
	out += "options(contrasts = c(\"contr.treatment\", \"contr.poly\"))\n";
	if (ex.any_glmmtmb())
	{
		out += "library(glmmTMB)\n";
		out += "if (packageVersion(\"glmmTMB\") < \"1.1.8\")\n";
		out += "    warning(\"This script was generated for glmmTMB >= 1.1.8.\")\n";
	}
	if (ex.any_gam())
	{
		out += "library(mgcv)\n";
		out += "if (packageVersion(\"mgcv\") < \"1.9\")\n";
		out += "    warning(\"This script was generated for mgcv >= 1.9.\")\n";
	}

	// ── Data ─────────────────────────────────────────────────────────
	out += make_data_section(ex);

	if (opts.include_comparison)
	{
		out += "\n" + rule("Comparison helpers");
		out += "# Phonometrica's estimates, compared with R's after each fit.\n";
		out += ".ref <- read.csv(\"phonometrica_estimates.csv\", check.names = FALSE, fileEncoding = \"UTF-8\",\n";
		out += "                 colClasses = c(rep(\"character\", 5), \"numeric\"))\n\n";
		out += "# R's coefficient name without backticks, interaction components sorted bytewise\n";
		out += "# (enc2utf8: the radix sort rejects non-ASCII strings in the native encoding).\n";
		out += ".canon <- function(x)\n";
		out += "    vapply(strsplit(gsub(\"`\", \"\", enc2utf8(x), fixed = TRUE), \":\", fixed = TRUE),\n";
		out += "           function(p) paste(sort(enc2utf8(p), method = \"radix\"), collapse = \":\"), \"\")\n\n";
		out += "# Random-effect SDs keyed by the position of their term in the formula: glmmTMB\n";
		out += "# passes group names through make.names(), so they cannot be matched by name.\n";
		out += ".sds <- function(m, scale = 1) {\n";
		out += "    vc <- VarCorr(m)$cond\n";
		out += "    unlist(lapply(seq_along(vc), function(k) {\n";
		out += "        s <- attr(vc[[k]], \"stddev\") * scale\n";
		out += "        setNames(unname(s), paste0(\"re\", k, \"|\", .canon(names(s))))\n";
		out += "    }))\n";
		out += "}\n\n";
		out += "# Tolerance on |Phonometrica - R| / max(1, |R|): lm/glm fits are exact; Laplace fits\n";
		out += "# agree to the optimizers' tolerance; random-effect SDs are the most sensitive.\n";
		out += ".tol_exact <- c(estimate = 1e-4, se = 1e-4, sd = 1e-3, sigma = 1e-4, nobs = 0,\n";
		out += "                loglik = 1e-4, aic = 1e-4, bic = 1e-4)\n";
		out += ".tol_laplace <- c(estimate = 5e-3, se = 5e-3, sd = 5e-2, sigma = 1e-2, theta = 2e-2,\n";
		out += "                  phi = 1e-2, nu = 2e-2, nobs = 0, loglik = 1e-3, aic = 1e-3, bic = 1e-3)\n";
		out += ".tol_mixed <- c(estimate = 2e-2, se = 2e-2, sd = 1e-1, sigma = 2e-2, theta = 5e-2,\n";
		out += "                phi = 2e-2, nu = 5e-2, nobs = 0, loglik = 1e-3, aic = 1e-3, bic = 1e-3,\n";
		out += "                df = 2e-2)\n";
		out += "# An estimate also agrees if it differs by at most 2% of its standard error: a\n";
		out += "# coefficient close to zero can differ by much more than 2% of its value while the\n";
		out += "# two programs agree on everything that matters for inference.\n";
		if (ex.any_gam())
		{
			out += "# GAMs: both programs select the smoothing parameters numerically. EDFs are on the\n";
			out += "# scale of max(1, |EDF|), log10(smoothing parameter) on the scale of max(1, |log10|).\n";
			out += ".tol_gam <- c(estimate = 2e-3, se = 5e-3, sigma = 1e-3, theta = 1e-2, phi = 1e-2,\n";
			out += "              nu = 1e-2, edf = 1e-2, log10_sp = 1e-2, nobs = 0, loglik = 1e-4, aic = 1e-4,\n";
			out += "              bic = 1e-4)\n";
		}
		out += ".tol_in_se <- 0.02\n\n";
		if (ex.any_gam())
		{
			out += "# EDF and log10(smoothing parameter) of each smooth of a GAM, keyed by mgcv's label.\n";
			out += "# `flat`: the smooth sits in its penalty null space (EDF within 0.01 of the null\n";
			out += "# space dimension: a straight line for bs = \"cr\", a zero variance for bs = \"re\"),\n";
			out += "# or the smoothing parameter is above 1e8. Any large value then gives the same fit,\n";
			out += "# so the smoothing parameter is not identified and is not compared.\n";
			out += "# A smooth with several smoothing parameters (te(), one per margin) has one row per\n";
			out += "# parameter after the first, keyed \"<label>#sp2\", \"#sp3\", ..., with no EDF.\n";
			out += ".smooths <- function(m) {\n";
			out += "    do.call(rbind, lapply(m$smooth, function(s) {\n";
			out += "        sp <- log10(m$sp[s$first.sp:s$last.sp])\n";
			out += "        # bs = \"fs\": the two ridges of the straight lines in increasing order (their order in mgcv\n";
			out += "        # depends on the rounding of two zero eigenvalues).\n";
			out += "        if (inherits(s, \"fs.interaction\") && length(sp) == 3) sp[2:3] <- sort(sp[2:3])\n";
			out += "        edf <- sum(m$edf[s$first.para:s$last.para])\n";
			out += "        key <- c(s$label, if (length(sp) > 1) paste0(s$label, \"#sp\", 2:length(sp)))\n";
			out += "        flat <- edf - as.numeric(s$null.space.dim) < 0.01 | sp > 8\n";
			out += "        data.frame(key = key, edf = c(edf, rep(NA, length(sp) - 1)), log10_sp = sp, flat = flat)\n";
			out += "    }))\n";
			out += "}\n\n";
			out += "# A GAM fit has converged if both the coefficients (inner iteration) and the\n";
			out += "# smoothing parameters (outer Newton iteration, or magic() for a Gaussian GCV fit) have.\n";
			out += ".gam_converged <- function(m) {\n";
			out += "    outer <- if (is.null(m$outer.info)) isTRUE(m$mgcv.conv$fully.converged)\n";
			out += "             else identical(m$outer.info$conv, \"full convergence\")\n";
			out += "    isTRUE(m$converged) && outer\n";
			out += "}\n\n";
		}
		out += ".compare <- function(model, label, beta, se, sd, disp, fit, tol, converged, weak = NULL,\n";
		out += "                     smooth = NULL, df = NULL) {\n";
		out += "    r <- rbind(\n";
		out += "        data.frame(key = .canon(names(beta)), quantity = \"estimate\", R = unname(beta)),\n";
		out += "        data.frame(key = .canon(names(se)), quantity = \"se\", R = unname(se)),\n";
		out += "        data.frame(key = as.character(names(sd)), quantity = rep(\"sd\", length(sd)),\n";
		out += "                   R = unname(sd)),\n";
		out += "        data.frame(key = rep(\"dispersion\", length(disp)), quantity = as.character(names(disp)),\n";
		out += "                   R = unname(disp)),\n";
		out += "        data.frame(key = \"fit\", quantity = names(fit), R = unname(fit)))\n";
		out += "    if (!is.null(df))\n";
		out += "        r <- rbind(r, data.frame(key = .canon(names(df)), quantity = \"df\", R = unname(df)))\n";
		out += "    if (!is.null(smooth))\n";
		out += "        r <- rbind(r, data.frame(key = smooth$key, quantity = \"edf\", R = smooth$edf),\n";
		out += "                   data.frame(key = smooth$key, quantity = \"log10_sp\", R = smooth$log10_sp))\n";
		out += "    ref <- .ref[.ref$model == model, ]\n";
		out += "    i <- match(paste(ref$key, ref$quantity, sep = \"\\r\"), paste(r$key, r$quantity, sep = \"\\r\"))\n";
		out += "    out <- data.frame(model = model, label = label, term = ref$term, quantity = ref$quantity,\n";
		out += "                      phonometrica = ref$value, R = r$R[i])\n";
		out += "    out$difference <- out$phonometrica - out$R\n";
		out += "    out$rel.difference <- out$difference / pmax(1, abs(out$R))\n";
		out += "    # For an estimate, the difference in units of R's standard error: the scale on\n";
		out += "    # which it matters for inference.\n";
		out += "    se_r <- r$R[match(paste(ref$key, \"se\", sep = \"\\r\"), paste(r$key, r$quantity, sep = \"\\r\"))]\n";
		out += "    out$diff.in.se <- ifelse(out$quantity == \"estimate\", out$difference / se_r, NA)\n";
		out += "    close <- abs(out$rel.difference) <= tol[out$quantity] + 1e-12\n";
		out += "    tiny <- out$quantity == \"estimate\" & abs(out$diff.in.se) <= .tol_in_se\n";
		out += "    ok <- (!is.na(close) & close) | (!is.na(tiny) & tiny)\n";
		out += "    # A smoothing parameter that is not identified (see .smooths) is not compared.\n";
		out += "    flat <- out$quantity == \"log10_sp\" &\n";
		out += "        (ref$key %in% smooth$key[smooth$flat] | (!is.na(out$phonometrica) & out$phonometrica > 8))\n";
		out += "    out$status <- ifelse(is.na(i), \"not in R\", ifelse(is.na(out$R), \"NA in R\",\n";
		out += "                  ifelse(ok, \"ok\", ifelse(flat, \"flat\", \"CHECK\"))))\n";
		out += "    out$converged <- converged\n";
		out += "    cat(\"\\n==== \", label, \": Phonometrica vs R ====\\n\\n\", sep = \"\")\n";
		out += "    if (!converged)\n";
		out += "        cat(\"NOTE: R reports that its own fit did not converge (or that its Hessian is not\\n\",\n";
		out += "            \"      positive definite). Differences below then reflect R's fit, not a defect\\n\",\n";
		out += "            \"      in Phonometrica's estimates.\\n\\n\", sep = \"\")\n";
		out += "    if (!is.null(weak)) {\n";
		out += "        cat(\"NOTE: Phonometrica flagged this fit as weakly identified:\\n\")\n";
		out += "        cat(strwrap(weak, indent = 6, exdent = 6), sep = \"\\n\")\n";
		out += "        cat(\"      Estimates along a flat direction of the likelihood (typically a random-effect\\n\",\n";
		out += "            \"      SD at or near zero) are not expected to agree between programs.\\n\\n\", sep = \"\")\n";
		out += "    }\n";
		out += "    shown <- format(out[c(\"term\", \"quantity\", \"phonometrica\", \"R\", \"difference\",\n";
		out += "                          \"rel.difference\", \"diff.in.se\", \"status\")], digits = 6)\n";
		out += "    shown$diff.in.se[is.na(out$diff.in.se)] <- \"\"   # only defined for estimates\n";
		out += "    print(shown, row.names = FALSE)\n";
		out += "    invisible(out)\n";
		out += "}\n";
	}

	for (size_t k = 0; k < ex.plans.size(); k++) out += make_model_block(ex, k, opts);

	if (opts.include_comparison)
	{
		out += "\n\n" + rule("Summary");
		out += "cmp <- rbind(";
		for (size_t k = 0; k < ex.plans.size(); k++)
		{
			if (k) out += ", ";
			out += "cmp" + ex.ids[k].substr(1);
		}
		out += ")\n";
		out += "cat(\"\\n==== Summary: Phonometrica vs R ====\\n\\n\")\n";
		out += "print(do.call(rbind, lapply(split(cmp, factor(cmp$model, levels = unique(cmp$model))),\n";
		out += "    function(x) data.frame(model = x$label[1], values = nrow(x),\n";
		out += "                           ok = sum(x$status %in% c(\"ok\", \"flat\")),\n";
		out += "                           check = sum(!x$status %in% c(\"ok\", \"flat\")),\n";
		out += "                           R.converged = x$converged[1]))),\n";
		out += "    row.names = FALSE)\n";
		out += "cat(\"\\nrel.difference is relative to max(1, |R|); diff.in.se is the difference between the\\n\",\n";
		out += "    \"estimates in units of R's standard error, and an estimate within 0.02 SE counts as\\n\",\n";
		out += "    \"agreeing. Coefficients and SEs should agree to\\n\",\n";
		out += "    \"several significant digits. For non-Gaussian mixed models the two programs use\\n\",\n";
		out += "    \"different Laplace implementations, so log-likelihoods may differ in the second\\n\",\n";
		out += "    \"decimal; random-effect SDs are the most sensitive quantity. The data frame `cmp`\\n\",\n";
		out += "    \"holds every comparison.\\n\", sep = \"\")\n";
		if (ex.any_gam())
		{
			out += "cat(\"\\nGAMs: \\\"flat\\\" marks a smoothing parameter that is not identified (the smooth is\\n\",\n";
			out += "    \"a straight line, or a zero variance for bs = \\\"re\\\"), so any large value gives the\\n\",\n";
			out += "    \"same fit; it is not a disagreement. See README.txt about by-factor smooths.\\n\", sep = \"\")\n";
		}
		if (!ex.skipped.empty())
		{
			out += "cat(\"\\nNot exported:\\n\")\n";
			for (auto &s : ex.skipped)
				out += "cat(" + r_string("  " + s.first + ": " + one_line(s.second) + "\n") + ")\n";
		}
	}

	out += "\n" + rule("Session");
	out += "sessionInfo()\n";
	return out;
}


// ── README.txt ───────────────────────────────────────────────────────

std::string make_readme(const Export &ex, const ExportROptions &opts)
{
	std::string out;
	out += "Phonometrica analysis exported to R\n";
	out += "===================================\n\n";
	if (!opts.analysis_path.empty()) out += "Analysis: " + str(opts.analysis_path) + "\n";
	out += "Exported: " + today() + " by Phonometrica " + phon_version() + "\n\n";

	out += "Models\n------\n\n";
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		const Model &m = *ex.plans[k].model;
		out += "  " + ex.ids[k].substr(1) + ". " + ex.labels[k] + "\n";
		out += "     " + str(m.formula) + "\n";
		if (m.is_bayesian())
			out += "     " + str(m.family) + " (" + ex.plans[k].fam->link + "), Bayesian, n = " + fmt_int(m.nobs) +
			       ", refitted with Stan in fit_bayes.R\n";
		else
			out += "     " + str(m.family) + " (" + ex.plans[k].fam->link + "), " + method_label(m) + ", n = " +
			       fmt_int(m.nobs) + ", fitted in R with " + engine_name(*ex.plans[k].model, ex.plans[k].engine) + "\n";
	}
	if (!ex.skipped.empty())
	{
		out += "\nNot exported:\n\n";
		for (auto &s : ex.skipped) out += "  " + s.first + ": " + one_line(s.second) + "\n";
	}
	out += "\n";

	// The frequentist models (fit.R) and the Bayesian ones (fit_bayes.R).
	const bool freq = ex.any_frequentist(), bayes = ex.any_bayesian();
	bool freq_glmmtmb = false, freq_gam = false;
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		if (ex.is_bayesian(k)) continue;
		freq_glmmtmb = freq_glmmtmb || ex.plans[k].engine == Engine::GlmmTMB;
		freq_gam = freq_gam || ex.plans[k].engine == Engine::Gam;
	}

	out += "Files\n-----\n\n";
	out += "  data.csv                    the data the models were fitted on\n";
	if (freq)
	{
		out += "  fit.R                       fits the same models in R\n";
		if (opts.include_comparison)
			out += "  phonometrica_estimates.csv  Phonometrica's estimates, read by fit.R\n";
	}
	if (bayes) out += stan_readme_files(opts.include_comparison);
	out += "  README.txt                  this file\n\n";

	if (freq)
	{
		out += "How to run\n----------\n\n";
		out += "Open fit.R in RStudio and use \"Source\", or run from a terminal in this folder:\n\n";
		out += "    Rscript fit.R\n\n";
		out += "The script must run with this folder as its working directory.\n";
		if (freq_glmmtmb)
			out += "It needs the glmmTMB package (install.packages(\"glmmTMB\")), version 1.1.8 or later.\n";
		if (freq_gam)
			out += "It needs the mgcv package (installed with R), version 1.9 or later.\n";
		out += "Each model has its own block in fit.R, which you can copy and run on its own after\n";
		out += "the \"Data\" section.\n\n";
	}
	if (bayes) out += stan_readme_section(ex, opts.include_comparison);

	const std::string script = freq ? "fit.R" : "fit_bayes.R";
	out += "About the data\n--------------\n\n";
	out += "data.csv holds every row used by at least one model and every column used by at\n";
	out += "least one model. Each block of " + script + " selects its model's rows the way Phonometrica\n";
	out += "did -- the rows with no missing value in that model's columns -- and checks that it\n";
	out += "finds exactly as many as Phonometrica used.\n\n";
	out += "Phonometrica fits models on the whole table, ignoring any filter applied in the\n";
	out += "table view: filtering is a display matter, and a filtered table is turned into a\n";
	out += "separate dataset with Subset.\n\n";
	out += "Categorical variables are given their levels explicitly in " + script + ", with\n";
	out += "Phonometrica's reference level first, so that coefficients have the same meaning in\n";
	out += "both programs.\n\n";

	bool student = false;
	for (size_t k = 0; k < ex.plans.size(); k++) student = student || (!ex.is_bayesian(k) && ex.plans[k].student_scaled);
	if (student)
	{
		out += "About Student t fits\n--------------------\n\n";
		out += "fit.R fits Student t models to a standardized response and transforms the\n";
		out += "estimates back, because glmmTMB's t_family does not converge reliably on a\n";
		out += "response in its original units (e.g. Hz). Student t is a location-scale family,\n";
		out += "so this is exact; nu is unchanged by the transform.\n\n";
	}

	if (freq_gam)
	{
		out += "About GAMs\n----------\n\n";
		out += "Models with smooth terms are fitted with mgcv::gam(). Each smooth is written with\n";
		out += "its basis spelled out (s(x) is a cubic regression spline, bs = \"cr\", in\n";
		out += "Phonometrica but a thin plate spline in mgcv), so that both programs use the same\n";
		out += "basis, constraint and penalty scaling. The smoothing parameters are selected by\n";
		out += "GCV (Gaussian) or UBRE (Poisson, binomial) -- method = \"GCV.Cp\" in mgcv -- or by\n";
		out += "REML when the model was fitted with REML. Negative binomial, beta and Student t\n";
		out += "GAMs are always fitted by REML, with theta, phi or sigma and nu estimated jointly.\n\n";
		out += "The comparison covers the parametric coefficients and their standard errors, the\n";
		out += "effective degrees of freedom (EDF) and log10(smoothing parameter) of each smooth\n";
		out += "(one per level of the by-variable of a by-factor smooth), the log-likelihood and\n";
		out += "the family's extra parameters. Phonometrica writes a smooth's coefficients\n";
		out += "differently (\"s(duration):a.1\" where mgcv writes \"s(duration):vowela.1\"); they\n";
		out += "are not compared one by one, since the EDF and smoothing parameter summarize them.\n";
		out += "Gaussian GAMs with AR(1) residuals are fitted with mgcv::bam(..., rho, AR.start,\n";
		out += "discrete = FALSE), with Phonometrica's rho and the same series: AR.start is\n";
		out += "rebuilt from the series column, after sorting by series and time if the model\n";
		out += "was fitted that way.\n";
		out += "Random smooths are written s(x, g, bs = \"fs\", xt = \"cr\", k = K) for the cubic version\n";
		out += "and s(x, g, bs = \"fs\", m = 1, k = K) for the thin plate version, Phonometrica's bare\n";
		out += "s(x, g, bs=fs) (mgcv's own default, m = 2, is not used: its fit depends on the order of\n";
		out += "the rows). When x has more\n";
		out += "than 2,000 distinct values, the thin plate basis is built on 2,000 of them: Phonometrica\n";
		out += "chooses them by rank, mgcv at random, so fit.R passes Phonometrica's (knots_*.txt) to\n";
		out += "gam() in its knots argument.\n";
		out += "The AIC and BIC of a REML or ML fit count an EDF corrected for the uncertainty of\n";
		out += "the smoothing parameters, as in gam(). They are not compared for models with AR(1)\n";
		out += "residuals, since bam() leaves a part of this correction out.\n\n";
		out += "A smoothing parameter marked \"flat\" is not identified: the smooth is a straight\n";
		out += "line (or, for bs = \"re\", has zero variance), and any large value gives the same\n";
		out += "fit. The EDF is still compared.\n\n";
		out += "When the selection criterion is nearly flat, the two programs can stop at\n";
		out += "different smoothing parameters. This happens most with by-factor smooths, which\n";
		out += "have one smoothing parameter per level: for a level with little curvature, GCV or\n";
		out += "UBRE can change very little over a wide range of values, and mgcv's Newton\n";
		out += "iteration may stop before the minimum Phonometrica finds (or the reverse). The EDF\n";
		out += "and smoothing parameter of that level then differ although both fits are valid,\n";
		out += "and the other levels and smooths should still agree. To see which solution is\n";
		out += "better, refit in R with Phonometrica's smoothing parameters (sp = 10^log10_sp in\n";
		out += "gam(), from phonometrica_estimates.csv) and compare the criterion, m$gcv.ubre.\n\n";
	}

	if (freq && opts.include_comparison)
	{
		out += "Reading the comparison\n----------------------\n\n";
		out += "After each model, fit.R prints Phonometrica's and R's values side by side, with\n";
		out += "their difference and a status column, and it ends with a summary of all models.\n";
		out += "\"ok\" means the two agree within the tolerance expected for this kind of model;\n";
		out += "\"CHECK\" means they differ by more than that. Fixed-effects linear and generalized\n";
		out += "linear models should agree almost exactly. Mixed models are fitted by numerical\n";
		out += "optimization in both programs, so small differences are normal, and random-effect\n";
		out += "standard deviations are the most sensitive quantity. If R reports that its own fit\n";
		out += "did not converge, the differences reflect R's fit rather than Phonometrica's.\n\n";
		out += "The data frame `cmp` holds all comparisons after the script has run.\n";
	}
	return out;
}

} // namespace export_detail

using namespace export_detail;


// =====================================================================
// Public API
// =====================================================================

String r_export_blocker(const Model &model)
{
	auto *fam = find_family(model.family);
	if (!fam)
		return String::format("The '%s' family cannot be exported to R.", model.family.data());
	if (!model.link.empty() && model.link != fam->link)
		return String::format("Only the %s link is supported for the %s family.", fam->link, fam->family);
	// Bayesian models go to Stan (export_stan.cpp), for the structures it covers.
	if (model.is_bayesian())
	{
		String reason = stan_export_blocker(model);
		if (!reason.empty()) return reason;
	}
	if (!model.has_source_rows())
		return "This model was saved by an older version of Phonometrica that did not record which rows "
		       "it was fitted on. Refit it to export it to R.";
	// The likelihood by quadrature (the "quadrature" option): the script refits
	// mixed models with glmmTMB, which has the Laplace approximation only, and
	// would report the difference between the two approximations as a
	// disagreement. lme4's glmer(nAGQ = n) is the same method for binomial and
	// Poisson responses (its log-likelihood leaves out constants, and
	// glmer.nb does not estimate theta with nAGQ > 1: on simulated counts,
	// theta = 0.24 for 1.46 by integration).
	if (model.quadrature > 1)
		return String::format("This model was fitted with quadrature of the likelihood (%ld nodes), which the exported script "
		                      "cannot reproduce: it refits mixed models with glmmTMB, which uses the Laplace approximation. "
		                      "In R, lme4's glmer(..., nAGQ = %ld) is the same method for binomial and Poisson models.",
		                      (long) model.quadrature, (long) model.quadrature);

	Formula f;
	try
	{
		f = Formula::parse(model.formula);
	}
	catch (std::exception &e)
	{
		return String::format("The model's formula cannot be read: %s", e.what());
	}
	if (f.has_smooth_terms() != model.has_smooth_terms())
		return "The smooth terms of this model do not match its formula. Refit it to export it to R.";
	if (f.has_smooth_terms() && f.has_random_effects())
		return "Models with both smooth terms and (1 | group) random effects cannot be exported to R.";
	if (model.has_smooth_terms() && model.smooth_log_lambda.size() != model.smooth_lambda_count())
		return "This model was saved by an older version of Phonometrica that did not record its smoothing "
		       "parameters. Refit it to export it to R.";

	return String();
}


String r_export_folder_name(const String &analysis_name)
{
	std::string out;
	for (unsigned char c : str(analysis_name))
	{
		bool bad = c < 0x20 || c == 0x7f || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
		           c == '"' || c == '<' || c == '>' || c == '|' || c == ' ' || c == '\t';
		if (bad)
		{
			if (!out.empty() && out.back() != '_') out += '_';
		}
		else
		{
			out += static_cast<char>(c);  // UTF-8 bytes pass through
		}
	}
	while (!out.empty() && (out.back() == '_' || out.back() == '.')) out.pop_back();
	while (!out.empty() && (out.front() == '_' || out.front() == '.')) out.erase(out.begin());
	if (out.empty()) out = "analysis";
	out += "_R";
	return String(out.c_str());
}


ExportRResult export_to_r(const std::vector<ExportRModel> &models, const DataTable &data, const String &dest_dir,
                          const ExportROptions &options)
{
	Export ex;
	// The Stan files of each Bayesian model, built with its plan so that a model
	// whose numbers cannot be written is left out like any other.
	std::map<std::string, StanModel> stan_models;   // by model id
	for (size_t i = 0; i < models.size(); i++)
	{
		const auto &em = models[i];
		std::string label = em.label.empty() ? "Model " + std::to_string(i + 1) : str(em.label);
		const std::string id = "m" + std::to_string(i + 1);
		try
		{
			Plan plan = make_plan(*em.model, data, options);
			if (em.model->is_bayesian()) stan_models[id] = make_stan_model(plan, id, label);
			ex.plans.push_back(std::move(plan));
			ex.ids.push_back(id);
			ex.labels.push_back(label);
		}
		catch (std::exception &e)
		{
			ex.skip(label, e.what(), em.model->is_bayesian());
		}
	}
	if (!ex.plans.empty()) build_columns(ex, data, options);

	ExportRResult result;
	for (auto &s : ex.skipped)
		result.skipped.push_back({String(s.first.c_str()), String(s.second.c_str())});
	if (ex.plans.empty())
	{
		std::string msg = models.size() == 1 ? std::string() : "None of the models can be exported to R.\n";
		for (auto &s : ex.skipped) msg += (models.size() == 1 ? "" : s.first + ": ") + s.second + "\n";
		if (!msg.empty() && msg.back() == '\n') msg.pop_back();
		fail(msg.empty() ? "There is no model to export." : msg);
	}

	// fit.R and phonometrica_estimates.csv hold the frequentist models only, and
	// fit_bayes.R the Bayesian ones: each script lists the models of its own
	// kind that were left out. Both read the same data.csv.
	Export fex = ex, bex = ex;
	fex.plans.clear(); fex.ids.clear(); fex.labels.clear(); fex.skipped.clear(); fex.skipped_bayesian.clear();
	bex.plans.clear(); bex.ids.clear(); bex.labels.clear(); bex.skipped.clear(); bex.skipped_bayesian.clear();
	std::vector<const StanModel *> stan_list;
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		Export &to = ex.is_bayesian(k) ? bex : fex;
		to.plans.push_back(ex.plans[k]);
		to.ids.push_back(ex.ids[k]);
		to.labels.push_back(ex.labels[k]);
		if (ex.is_bayesian(k)) stan_list.push_back(&stan_models.at(ex.ids[k]));
	}
	for (size_t j = 0; j < ex.skipped.size(); j++)
		(ex.skipped_bayesian[j] ? bex : fex).skip(ex.skipped[j].first, ex.skipped[j].second, ex.skipped_bayesian[j]);
	const bool freq = !fex.plans.empty(), bayes = !bex.plans.empty();

	// Generate everything before touching the disk, so that a failure leaves
	// no half-written folder behind.
	std::string data_csv = make_data_csv(ex, data);
	std::string readme = make_readme(ex, options);
	std::string fit_r, estimates;
	if (freq)
	{
		fit_r = make_fit_r(fex, options);
		if (options.include_comparison) estimates = make_estimates_csv(fex);
	}
	std::string fit_bayes, bayes_estimates;
	if (bayes)
	{
		fit_bayes = make_fit_bayes_r(bex, stan_list, options);
		if (options.include_comparison) bayes_estimates = make_bayesian_estimates_csv(bex, stan_list);
	}

	if (filesystem::exists(dest_dir) && !filesystem::is_directory(dest_dir))
		fail("Cannot export to " + str(dest_dir) + ": a file with this name already exists.");
	make_directories(dest_dir);

	result.directory = dest_dir;
	for (auto &l : ex.labels) result.exported.append(String(l.c_str()));
	const std::string_view dir(dest_dir.data(), dest_dir.size());
	auto write_one = [&](const char *name, const std::string &content) {
		String path = filesystem::join(dir, name);
		write_file(path, content);
		result.files.append(path);
	};
	// A file of an earlier export into the same folder that this export does not
	// write would no longer match the models.
	auto remove_stale = [&](const char *name) {
		String stale = filesystem::join(dir, name);
		if (filesystem::exists(stale) && !filesystem::is_directory(stale)) filesystem::remove_file(stale);
	};
	write_one("README.txt", readme);
	write_one("data.csv", data_csv);
	if (freq)
		write_one("fit.R", fit_r);
	else
		remove_stale("fit.R");
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		for (size_t j = 0; j < ex.plans[k].tp_knots.size(); j++)
		{
			std::string content;
			// The shortest decimal form that reads back as the same double, whatever the locale.
			for (double v : ex.plans[k].tp_knots[j].knots) content += fmt_num(v) + "\n";
			write_one(tp_knots_file(ex.ids[k], j).c_str(), content);
		}
	}
	if (freq && options.include_comparison)
		write_one("phonometrica_estimates.csv", estimates);
	else
		remove_stale("phonometrica_estimates.csv");

	// Bayesian models: fit_bayes.R, bayesian_estimates.csv and stan/m<k>/.
	// bayesian_comparison.csv is written by fit_bayes.R: one from an earlier run
	// describes other models, or the same models fitted earlier.
	remove_stale("bayesian_comparison.csv");
	if (bayes)
		write_one("fit_bayes.R", fit_bayes);
	else
		remove_stale("fit_bayes.R");
	if (bayes && options.include_comparison)
		write_one("bayesian_estimates.csv", bayes_estimates);
	else
		remove_stale("bayesian_estimates.csv");
	write_stan_files(dest_dir, bex.ids, stan_list, result.files);
	return result;
}


ExportRResult export_to_r(const Model &model, const DataTable &data, const String &dest_dir,
                          const ExportROptions &options)
{
	return export_to_r(std::vector<ExportRModel>{{&model, model.label}}, data, dest_dir, options);
}

} // namespace phonometrica::stats
