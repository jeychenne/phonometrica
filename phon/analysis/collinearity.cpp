/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Created: 27/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: the generalized variance inflation factor is that of Fox & Monette (1992), computed from the covariance    *
 * of the estimates as vif() of the R package car does (John Fox, Sanford Weisberg; GNU GPL version 2 or later). Its   *
 * computation on the contrasts between marginal means is Phonometrica's own; validated against car 3.1-5.             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <phon/analysis/collinearity.hpp>
#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/predict.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica::stats {

namespace {

constexpr double not_a_number = std::numeric_limits<double>::quiet_NaN();

// The rows [start, start + count) of the covariance that belong to a term.
struct Block
{
	intptr_t start = 0, count = 0;
};

double log_det(const Eigen::MatrixXd &A)
{
	Eigen::LLT<Eigen::MatrixXd> llt(A);
	if (llt.info() != Eigen::Success) return not_a_number;
	double sum = 0;
	for (intptr_t i = 0; i < A.rows(); i++) sum += std::log(llt.matrixLLT()(i, i));
	return 2 * sum;
}

// The correlation matrix of a covariance matrix and its inverse. False if it is not positive definite.
bool correlation(const Eigen::MatrixXd &C, Eigen::MatrixXd &R, Eigen::MatrixXd &inverse)
{
	const intptr_t n = C.rows();
	for (intptr_t i = 0; i < n; i++)
		if (!(C(i, i) > 0) || !std::isfinite(C(i, i))) return false;
	const Eigen::VectorXd scale = C.diagonal().cwiseSqrt().cwiseInverse();
	R = scale.asDiagonal() * C * scale.asDiagonal();
	R = (0.5 * (R + R.transpose())).eval();
	Eigen::LLT<Eigen::MatrixXd> llt(R);
	if (llt.info() != Eigen::Success) return false;
	inverse = llt.solve(Eigen::MatrixXd::Identity(n, n));
	return inverse.allFinite();
}

// log GVIF of a block. det(R_kk) / det(R) is the determinant of the block of the inverse.
double log_gvif(const Eigen::MatrixXd &R, const Eigen::MatrixXd &inverse, const Block &b)
{
	// At least 1: rounding can give a slightly lower value for a term that is orthogonal to the others.
	const double v = log_det(R.block(b.start, b.start, b.count, b.count)) +
	                 log_det(inverse.block(b.start, b.start, b.count, b.count));
	return v < 0 ? 0.0 : v;
}

// The contrasts to compare: those of the terms of the formula, then those of the variables or interactions that the
// model contains without a term of their own (y ~ a + a:b contains b), as long as they are not combinations of the
// former (y ~ x + x:f: the contrasts of f are those of the interaction multiplied by the mean of x). The columns
// are compared in units of the standard errors of the coefficients, so that the result does not depend on the units of the
// predictors.
std::vector<TermContrasts> independent_terms(const std::vector<TermContrasts> &terms, const std::vector<bool> &written,
                                             const Eigen::VectorXd &se, intptr_t &rank)
{
	const intptr_t p = se.size();
	Eigen::MatrixXd Q(p, 0);
	std::vector<bool> keep(terms.size(), false);
	for (int pass = 0; pass < 2; pass++)
	{
		for (size_t t = 0; t < terms.size(); t++)
		{
			if (written[t] != (pass == 0)) continue;
			const Eigen::MatrixXd rows = terms[t].L.leftCols(p) * se.asDiagonal();
			Eigen::MatrixXd basis = Q;
			bool independent = true;
			for (intptr_t i = 0; i < rows.rows() && independent; i++)
			{
				Eigen::VectorXd v = rows.row(i).transpose();
				const double norm = v.norm();
				if (!(norm > 0) || basis.cols() == p) { independent = false; break; }
				v /= norm;
				for (int k = 0; k < 2; k++) v -= basis * (basis.transpose() * v);
				const double rest = v.norm();
				if (rest < 1e-7) { independent = false; break; }
				basis.conservativeResize(Eigen::NoChange, basis.cols() + 1);
				basis.col(basis.cols() - 1) = v / rest;
			}
			if (!independent) continue;
			Q = std::move(basis);
			keep[t] = true;
		}
	}
	rank = Q.cols();
	std::vector<TermContrasts> out;
	for (size_t t = 0; t < terms.size(); t++)
		if (keep[t]) out.push_back(terms[t]);
	return out;
}

std::string str(const String &s)
{
	return std::string(s.data(), (size_t) s.size());
}

// The name of a term with `sign` between its variables. A name can itself contain a colon, so that the variables are
// taken from the design.
std::vector<std::string> term_names(const DesignLayout &layout, const std::vector<TermContrasts> &terms, const std::string &sign)
{
	std::vector<std::string> out;
	for (auto &t : terms)
	{
		std::string name;
		for (size_t i = 0; i < t.vars.size(); i++)
		{
			if (i > 0) name += sign;
			name += str(layout.info(t.vars[i]).name);
		}
		out.push_back(name);
	}
	return out;
}

std::string decimals(double v, int n)
{
	char buf[64];
	std::snprintf(buf, sizeof buf, "%.*f", n, v);
	return buf;
}

// A VIF: two decimals below 10, one above.
std::string vif_text(double v)
{
	return std::isnan(v) ? "-" : decimals(v, v < 9.995 ? 2 : 1);
}

std::string join(const std::vector<std::string> &items)
{
	std::string out;
	for (size_t i = 0; i < items.size(); i++)
	{
		if (i > 0) out += (i + 1 == items.size()) ? " and " : ", ";
		out += items[i];
	}
	return out;
}

std::vector<intptr_t> sorted_variables(std::vector<intptr_t> vars)
{
	std::sort(vars.begin(), vars.end());
	vars.erase(std::unique(vars.begin(), vars.end()), vars.end());
	return vars;
}

} // anonymous namespace


double CollinearityResult::max_vif() const
{
	double out = 0;
	for (intptr_t i = 0; i < vif.size(); i++) out = std::max(out, vif[i]);
	return out;
}


CollinearityResult collinearity(const Model &model)
{
	if (!model.has_vcov()) {
		throw error("The model has no variance-covariance matrix (required for the variance inflation factors)");
	}
	const char *too_few = "The variance inflation factors compare the terms of a model: this model has fewer than two terms "
	                      "in its parametric part";
	if (!model.has_variable_info()) throw error(too_few);

	const DesignLayout layout(model);
	const intptr_t p = model.nfixed;
	Eigen::Map<const Matrix<double>> V_full(model.vcov.data(), model.vcov.nrow(), model.vcov.ncol());
	const Eigen::MatrixXd V = V_full.topLeftCorner(p, p);
	if (!V.allFinite() || !(V.diagonal().minCoeff() > 0)) {
		throw error("The variance inflation factors cannot be computed: some coefficients have no standard error");
	}

	// The terms of the formula, and those that they imply.
	const auto formula_terms = layout.term_variables();
	const auto formula_columns = layout.term_columns();
	auto formula_index = [&](const std::vector<intptr_t> &vars) {
		for (size_t i = 0; i < formula_terms.size(); i++)
			if (sorted_variables(formula_terms[i]) == vars) return (intptr_t) i;
		return (intptr_t) -1;
	};
	CollinearityResult result;
	for (auto &vars : formula_terms)
		if (sorted_variables(vars).size() > 1) result.interaction = true;

	const auto all = term_contrasts(model);
	std::vector<bool> written;
	for (auto &t : all) written.push_back(formula_index(t.vars) >= 0);
	intptr_t rank = 0;
	const auto terms = independent_terms(all, written, V.diagonal().cwiseSqrt(), rank);

	// With the constant, the contrasts span the coefficients. Without an intercept or a factor in its place there is
	// no constant, and the correlations around the means of the predictors have no meaning.
	if (rank != p - 1)
	{
		if (!layout.has_intercept()) {
			throw error("The variance inflation factors are not defined for a model without an intercept");
		}
		throw error("The variance inflation factors cannot be computed for the terms of this formula");
	}
	if (terms.size() < 2) throw error(too_few);

	Eigen::MatrixXd L(rank, p);
	std::vector<Block> blocks;
	intptr_t at = 0;
	for (auto &t : terms)
	{
		blocks.push_back({ at, t.L.rows() });
		L.middleRows(at, t.L.rows()) = t.L.leftCols(p);
		at += t.L.rows();
	}
	Eigen::MatrixXd R, inverse;
	if (!correlation(L * V * L.transpose(), R, inverse)) {
		throw error("The variance inflation factors cannot be computed: the covariance matrix of the coefficients is "
		            "singular");
	}

	// The coefficients as they are coded, without the intercept.
	Eigen::MatrixXd R_coded, inverse_coded;
	const bool coded = layout.has_intercept() && correlation(V.bottomRightCorner(p - 1, p - 1), R_coded, inverse_coded);

	for (size_t t = 0; t < terms.size(); t++)
	{
		const Block &b = blocks[t];
		const double lg = log_gvif(R, inverse, b);
		if (std::isnan(lg)) {
			throw error("The variance inflation factors cannot be computed: the covariance matrix of the coefficients is "
			            "singular");
		}
		const double df = double(b.count);
		result.term.append(terms[t].name);
		result.order.append((intptr_t) terms[t].vars.size());
		result.df.append(df);
		result.gvif.append(std::exp(lg));
		result.vif.append(std::exp(lg / df));
		result.se_factor.append(std::exp(lg / (2 * df)));

		double as_coded = not_a_number;
		const intptr_t f = formula_index(terms[t].vars);
		if (coded && f >= 0)
		{
			auto [start, count] = formula_columns[(size_t) f];
			as_coded = std::exp(log_gvif(R_coded, inverse_coded, { start - 1, count }) / double(count));
		}
		result.vif_coded.append(as_coded);

		// The term responsible for most of the inflation. Without the term k, the information on the others is their
		// block of the inverse, and their covariance is R less its projection on k: only det(R_jj) changes.
		String source;
		if (std::exp(lg / df) >= vif_moderate)
		{
			double lowest = std::numeric_limits<double>::infinity();
			for (size_t k = 0; k < terms.size(); k++)
			{
				if (k == t) continue;
				const Block &o = blocks[k];
				const Eigen::MatrixXd R_ok = R.block(o.start, b.start, o.count, b.count);
				Eigen::LLT<Eigen::MatrixXd> llt(R.block(o.start, o.start, o.count, o.count));
				if (llt.info() != Eigen::Success) continue;
				const double d = log_det(R.block(b.start, b.start, b.count, b.count) - R_ok.transpose() * llt.solve(R_ok));
				if (d < lowest)
				{
					lowest = d;
					source = terms[k].name;
				}
			}
		}
		result.source.append(source);
	}
	return result;
}


Array<String> high_vif_terms(const Model &model)
{
	Array<String> terms;
	if (!model.has_vcov() || !model.has_variable_info()) return terms;
	try
	{
		const auto result = collinearity(model);
		for (intptr_t i = 0; i < result.term.size(); i++)
			if (result.vif[i] >= vif_high) terms.append(result.term[i]);
	}
	catch (std::exception &) { }
	return terms;
}

std::vector<String> collinearity_notes(const Model &model, const CollinearityResult &r, const String &sign)
{
	const DesignLayout layout(model);
	// The names with the sign, by the position of the term in the result.
	std::vector<TermContrasts> shown;
	for (auto &t : term_contrasts(model))
		for (intptr_t i = 0; i < r.term.size(); i++)
			if (r.term[i] == t.name) { shown.push_back(t); break; }
	const auto names = term_names(layout, shown, str(sign));
	auto name_of = [&](const String &term) {
		for (size_t i = 0; i < shown.size(); i++)
			if (shown[i].name == term) return names[i];
		return str(term);
	};

	std::vector<std::string> out;
	std::vector<intptr_t> high, only_coded;
	double max_coded = 0;
	for (intptr_t i = 0; i < r.term.size(); i++)
	{
		if (r.vif[i] >= vif_moderate) high.push_back(i);
		else if (r.interaction && r.vif_coded[i] >= vif_moderate)
		{
			only_coded.push_back(i);
			max_coded = std::max(max_coded, r.vif_coded[i]);
		}
	}

	if (high.empty()) out.push_back("No sign of problematic collinearity: all the VIFs are below 5.");

	// The terms that overlap with others, the worst first.
	if (!high.empty())
	{
		std::stable_sort(high.begin(), high.end(), [&](intptr_t a, intptr_t b) { return r.vif[a] > r.vif[b]; });
		const std::string se = model.is_bayesian() ? "posterior standard deviation" : "standard error";
		auto source_of = [&](intptr_t i) {
			for (intptr_t k = 0; k < r.term.size(); k++)
				if (k != i && r.term[k] == r.source[i]) return k;
			return (intptr_t) -1;
		};
		std::string text;
		std::vector<intptr_t> done;
		bool interaction = false;
		int sentences = 0;
		for (auto i : high)
		{
			if (r.order[i] > 1) interaction = true;
			if (sentences == 3 || std::find(done.begin(), done.end(), i) != done.end()) continue;
			if (sentences++ > 0) text += " ";
			const std::string name = name_of(r.term[i]), factor = decimals(r.se_factor[i], 1);
			const intptr_t other = source_of(i);
			if (other >= 0 && r.vif[other] >= vif_moderate && source_of(other) == i)
			{
				// Two terms that overlap with each other: one sentence for both.
				done.push_back(other);
				const std::string factor2 = decimals(r.se_factor[other], 1);
				text += name + " and " + name_of(r.term[other]) + " overlap: their " + se + "s are about " + factor +
				        (factor2 == factor ? "" : " and " + factor2) + " times larger than if they were unrelated to the other terms.";
				continue;
			}
			const bool one = r.df[i] == 1;
			text += "The " + se + (one ? "" : "s") + " of " + name + (one ? " is " : " are on average ") + "about " + factor +
			        " times larger than if " + name + " were unrelated to the other terms";
			if (other >= 0) text += ", mainly because of " + name_of(r.term[other]);
			text += ".";
		}
		out.push_back(text);
		out.push_back("The effects of terms with a high VIF are difficult to separate and are estimated with less precision, but "
		              "the predictions within the range of the data are not affected. A high VIF is not in itself a "
		              "reason to remove a predictor.");
		if (interaction)
			out.push_back("A high VIF for an interaction can also indicate that some combinations of its variables have few "
			              "observations.");
	}

	// The values that come from the coding of the interactions.
	if (!only_coded.empty())
	{
		std::vector<std::string> list;
		bool numeric = false, treatment = false;
		for (auto i : only_coded) list.push_back(name_of(r.term[i]));
		intptr_t interactions = 0;
		for (auto &vars : layout.term_variables())
		{
			if (sorted_variables(vars).size() < 2) continue;
			interactions++;
			for (auto v : vars)
			{
				if (layout.info(v).numeric) numeric = true;
				else if (!layout.info(v).sum_contrasts) treatment = true;
			}
		}
		std::string text = (list.size() == 1 ? "The VIF of " : "The VIFs of ") + join(list) +
		    (list.size() == 1 ? " is high as coded (" : " are high as coded (up to ") + vif_text(max_coded) +
		    "). This is expected in a model with an interaction, and it is not a sign of collinearity between the "
		    "predictors: the coefficients of a predictor describe its effect when the variables it interacts with are ";
		text += (numeric && treatment) ? "equal to zero or at their reference level" : numeric ? "equal to zero" : "at their reference level";
		text += ". No correction is needed. ";
		text += numeric ? "Centering the numeric predictors lowers these values and makes the coefficients easier to interpret"
		                : "Sum contrasts lower these values";
		if (model.is_bayesian())
			text += numeric ? ", but does not change the predictions." : ", but do not change the predictions.";
		else
			text += std::string(numeric ? ", but changes" : ", but change") + " neither the predictions nor the " +
			        (interactions == 1 ? "test of the interaction." : "tests of the terms.");
		out.push_back(text);
	}

	if (model.is_bayesian())
		out.push_back("The VIFs are calculated from the posterior covariance of the coefficients. Informative priors lower them.");
	if (model.has_smooth_terms())
		out.push_back("Only the parametric terms are compared: their overlap with the smooth terms is not measured.");

	std::vector<String> notes;
	for (auto &s : out) notes.push_back(String(s));
	return notes;
}


String format_collinearity_text(const Model &model, const CollinearityResult &r)
{
	std::string out = "\nVariance inflation factors:\n";
	const String w = posthoc_fit_warning(model);
	if (!w.empty()) out += str(w) + "\n";
	out += "\n";

	size_t width = 16;
	for (intptr_t i = 0; i < r.term.size(); i++) width = std::max(width, (size_t) r.term[i].size());
	auto left = [](std::string s, size_t w) { s.resize(std::max(w, s.size()), ' '); return s; };
	auto right = [](const std::string &s, size_t w) { return std::string(s.size() < w ? w - s.size() : 0, ' ') + s; };
	out += left("Term", width) + right("df", 6) + right("VIF", 10) + right("SE.factor", 12);
	if (r.interaction) out += right("as.coded", 12);
	out += "\n";
	for (intptr_t i = 0; i < r.term.size(); i++)
	{
		out += left(str(r.term[i]), width) + right(decimals(r.df[i], 0), 6) + right(vif_text(r.vif[i]), 10) +
		       right(decimals(r.se_factor[i], 2), 12);
		if (r.interaction) out += right(vif_text(r.vif_coded[i]), 12);
		out += "\n";
	}
	out += "\n";
	for (auto &note : collinearity_notes(model, r)) out += str(note) + "\n";
	out += "\n";
	return String(out);
}

} // namespace phonometrica::stats
