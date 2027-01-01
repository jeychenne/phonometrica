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
 * Created: 03/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: the likelihood-ratio comparison of mixed models follows the conventions of lme4's anova() (lme4: Douglas   *
 * Bates, Martin Mächler, Ben Bolker, Steven Walker; GNU GPL version 2 or later), with a different rule for refitting  *
 * REML fits (see anova_compare); validated against lme4 1.1-38.                                                       *
 *                                                                                                                     *
 * itsadug. The comparison of models with smooth terms by their ML scores adapts the rule of compareML from the R      *
 * package itsadug, version 2.4.1, by Jacolien van Rij, Martijn Wieling, R. Harald Baayen and Hedderik van Rijn (GNU   *
 * General Public License version 2 or later, "GPL (>= 2)"; https://CRAN.R-project.org/package=itsadug), read in its   *
 * source: the statistic, its degrees of freedom and the cases without a test (see "ML scores of models with smooth    *
 * terms"); included here under the GNU GPL version 3 or later, which itsadug's licence allows. Validated against      *
 * itsadug 2.4.1.                                                                                                      *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.6 (Anthropic), based  *
 * on published statistical literature and reference R implementations.                                                *
 * All AI-assisted logic has been manually audited, refactored, and validated against a diverse suite of datasets and  *
 * reference R packages to ensure mathematical accuracy and implementation integrity.                                  *
 * While every effort has been made to ensure reliability, this software is provided without a guarantee of being      *
 * bug-free. In the event that discrepancies or errors are discovered, the author will do his best to address them.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <algorithm>
#include <numeric>
#include <limits>
#include <random>
#include <string>
#include <boost/math/distributions/chi_squared.hpp>
#include <phon/statistics/model_comparison.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/regression.hpp>

namespace phonometrica::stats {

// =====================================================================
// Helpers for nestedness checking
// =====================================================================

// Check whether every FixedTerm in `small` exists in `large`.
static bool fixed_terms_subset(const Array<FixedTerm> &small, const Array<FixedTerm> &large)
{
	for (intptr_t i = 0; i < small.size(); i++)
	{
		bool found = false;
		for (intptr_t j = 0; j < large.size(); j++)
		{
			if (small[i] == large[j]) { found = true; break; }
		}
		if (!found) return false;
	}
	return true;
}

// Check whether every SmoothTerm in `small` has a matching term in `large`.
// We match on (variable, by, basis) but allow k to differ, since a higher-k
// smooth in the larger model nests a lower-k smooth of the same covariate.
static bool smooth_terms_subset(const Array<SmoothTerm> &small, const Array<SmoothTerm> &large)
{
	for (intptr_t i = 0; i < small.size(); i++)
	{
		bool found = false;
		for (intptr_t j = 0; j < large.size(); j++)
		{
			if (small[i].variable == large[j].variable &&
			    small[i].by == large[j].by &&
			    small[i].basis == large[j].basis)
			{
				found = true;
				break;
			}
		}
		if (!found) return false;
	}
	return true;
}

// Check whether every RandomTerm in `small` has a matching (or more complex)
// counterpart in `large`.
// A random term (1 + a | g) in `small` is nested in (1 + a + b | g) in `large`
// if they share the same group, the intercept is compatible, and the small
// term's slopes are a subset of the large term's slopes.
static bool random_terms_subset(const Array<RandomTerm> &small, const Array<RandomTerm> &large)
{
	for (intptr_t si = 0; si < small.size(); si++)
	{
		const auto &st = small[si];
		bool found = false;

		for (intptr_t li = 0; li < large.size(); li++)
		{
			const auto &lt = large[li];
			if (st.group != lt.group) continue;

			// If small has an intercept, large must also have one.
			if (st.intercept && !lt.intercept) continue;

			// Every slope in small must appear in large.
			bool slopes_ok = true;
			for (intptr_t k = 0; k < st.slopes.size(); k++)
			{
				bool slope_found = false;
				for (intptr_t m = 0; m < lt.slopes.size(); m++)
				{
					if (st.slopes[k] == lt.slopes[m]) { slope_found = true; break; }
				}
				if (!slope_found) { slopes_ok = false; break; }
			}
			if (slopes_ok) { found = true; break; }
		}

		if (!found) return false;
	}
	return true;
}


bool formulas_nested(const Formula &small, const Formula &large)
{
	// The response must be the same.
	if (small.response != large.response) return false;

	// An offset is part of the linear predictor with a fixed coefficient: the
	// models of one offset do not contain those of another.
	if (small.offset != large.offset) return false;

	// If the small model has an intercept, the large model must too.
	// (The opposite is fine: small has no intercept, large has one.)
	if (small.intercept && !large.intercept) return false;

	if (!fixed_terms_subset(small.fixed, large.fixed)) return false;
	if (!smooth_terms_subset(small.smooth, large.smooth)) return false;
	if (!random_terms_subset(small.random, large.random)) return false;

	return true;
}


// =====================================================================
// ANOVA comparison
// =====================================================================

// The response of a model's formula (the text before '~' if the formula cannot be parsed).
static String model_response(const Model &m)
{
	try
	{
		return Formula::parse(m.formula).response;
	}
	catch (...)
	{
		std::string f(m.formula.data(), (size_t) m.formula.size());
		auto tilde = f.find('~');
		std::string lhs = tilde == std::string::npos ? f : f.substr(0, tilde);
		lhs.erase(lhs.find_last_not_of(" \t") + 1);
		lhs.erase(0, lhs.find_first_not_of(" \t"));
		return String(lhs.c_str());
	}
}

static std::string fmt(const char *format, ...)
#if defined(__GNUC__)
	__attribute__((format(printf, 1, 2)))
#endif
	;

static std::string fmt(const char *format, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, format);
	vsnprintf(buf, sizeof(buf), format, args);
	va_end(args);
	return buf;
}

static std::string str(const String &s)
{
	return std::string(s.data(), (size_t) s.size());
}

// Display labels of the models (1-based), for messages and tables.
static std::vector<int> display_labels(size_t n, const std::vector<int> &labels)
{
	std::vector<int> lbl(n);
	for (size_t i = 0; i < n; i++)
		lbl[i] = (labels.size() == n) ? labels[i] + 1 : (int) i + 1;
	return lbl;
}

// "Model 2", "Models 1 and 2", "Models 1, 2 and 3".
static std::string name_models(const std::vector<int> &lbl)
{
	std::string out = lbl.size() == 1 ? "Model " : "Models ";
	for (size_t i = 0; i < lbl.size(); i++)
	{
		if (i > 0) out += (i + 1 == lbl.size()) ? " and " : ", ";
		out += std::to_string(lbl[i]);
	}
	return out;
}

// The pairs of models that share a message: "Models 1 and 2", or
// "Models 1 and 2, 1 and 3".
struct PairList
{
	std::string text;

	void add(int a, int b)
	{
		if (a > b) std::swap(a, b);
		text += (text.empty() ? "Models " : ", ") + std::to_string(a) + " and " + std::to_string(b);
	}

	bool empty() const { return text.empty(); }
};


// =====================================================================
// The same observations (audit A6-F8)
// =====================================================================

// Whether two models were fitted to the same table, as far as can be told: the
// tables have the same number of rows (0: not recorded, models saved by an
// earlier version). Their row numbers can then be compared.
static bool same_table(const Model &a, const Model &b)
{
	return a.source_row_count == b.source_row_count && (intptr_t) a.source_rows.size() == a.nobs
	       && (intptr_t) b.source_rows.size() == b.nobs;
}

static bool same_value(double a, double b)
{
	return a == b || std::abs(a - b) <= 1e-9 * std::max(std::abs(a), std::abs(b)) || (std::isnan(a) && std::isnan(b));
}

// The observations of a model in the order of the table (a GAM with AR(1)
// residuals sorts them by series and time).
static std::vector<intptr_t> table_order(const Model &m)
{
	std::vector<intptr_t> order((size_t) m.nobs);
	std::iota(order.begin(), order.end(), (intptr_t) 0);
	if (!std::is_sorted(m.source_rows.begin(), m.source_rows.end()))
		std::stable_sort(order.begin(), order.end(),
		                 [&](intptr_t i, intptr_t j) { return m.source_rows[(size_t) i] < m.source_rows[(size_t) j]; });
	return order;
}

// How the observations of two models differ, in a sentence; empty if they are
// the same: as many of them, the same rows when the models come from the same
// table, and the same values of the response. Two tables with the same rows (a
// file loaded twice, a copy without the incomplete rows) give the same data.
static std::string pair_data_difference(const Model &a, const Model &b, int la, int lb)
{
	const std::string both = fmt("Models %d and %d", la, lb);
	if (a.nobs != b.nobs)
		return both + fmt(" have %ld and %ld observations", (long) a.nobs, (long) b.nobs);

	const bool by_row = same_table(a, b);
	std::vector<intptr_t> ia, ib;
	if (by_row)
	{
		ia = table_order(a);
		ib = table_order(b);
		intptr_t i = 0, j = 0, common = 0;
		while (i < a.nobs && j < b.nobs)
		{
			intptr_t ra = a.source_rows[(size_t) ia[(size_t) i]], rb = b.source_rows[(size_t) ib[(size_t) j]];
			if (ra == rb) { common++; i++; j++; }
			else if (ra < rb) i++;
			else j++;
		}
		if (common < a.nobs)
			return both + fmt(" both have %ld observations, but %ld of them %s not the same", (long) a.nobs,
			                  (long) (a.nobs - common), a.nobs - common == 1 ? "is" : "are");
	}
	if (a.y.size() == a.nobs && b.y.size() == b.nobs)
	{
		for (intptr_t i = 0; i < a.nobs; i++)
			if (!same_value(a.y[by_row ? ia[(size_t) i] : i], b.y[by_row ? ib[(size_t) i] : i]))
				return both + fmt(" both have %ld observations, but not the same values of the response in the same order",
				                  (long) a.nobs);
	}
	return {};
}

// The same for a set of models: a message that says what to do, empty when
// they were all fitted to the same observations.
static String data_difference(const std::vector<const Model *> &models, const std::vector<int> &lbl)
{
	std::string how;
	bool same_n = true;
	for (auto *m : models) if (m->nobs != models[0]->nobs) same_n = false;
	if (!same_n && models.size() > 2)
	{
		how = "The numbers of observations are";
		for (size_t i = 0; i < models.size(); i++)
			how += fmt("%s %ld (model %d)", i == 0 ? "" : i + 1 == models.size() ? " and" : ",", (long) models[i]->nobs, lbl[i]);
	}
	else
	{
		for (size_t j = 1; j < models.size() && how.empty(); j++)
			how = pair_data_difference(*models[0], *models[j], lbl[0], lbl[j]);
	}
	if (how.empty()) return String();
	return String("The models were not fitted to the same observations, so they cannot be compared. " + how
	              + ". A row with a missing value in any variable of a model is left out of its fit: refit the models on the "
	                "rows that are complete for the variables of all of them.");
}


// =====================================================================
// Nesting (audit A6-F9)
// =====================================================================

// The columns of the fixed part of a model, when its design matrix is stored.
static bool has_design(const Model &m)
{
	return m.nobs > 0 && m.nfixed >= 0 && m.X.ndim() == 2 && m.X.nrow() == m.nobs && m.X.ncol() >= m.nfixed;
}

// The observations of two models are in the same order (they are the same
// observations: see pair_data_difference).
static bool aligned(const Model &a, const Model &b)
{
	return !same_table(a, b) || a.source_rows == b.source_rows;
}

// Whether the columns of A are linear combinations of those of B. The columns
// are scaled to length 1, and centred first when the columns of B span the
// constant, so that the answer depends neither on their units nor on their
// origins (a year, a duration in samples).
static bool spanned_by(Eigen::MatrixXd A, Eigen::MatrixXd B)
{
	using namespace Eigen;
	const double tol = 1e-8;
	const intptr_t n = B.rows();
	auto scale = [](MatrixXd &M, bool centre) {
		for (intptr_t j = 0; j < M.cols(); j++)
		{
			const double length = M.col(j).norm();
			if (centre) M.col(j).array() -= M.col(j).mean();
			const double s = M.col(j).norm();
			// A constant column, once centred, is rounding error.
			if (s > 1e-12 * length) M.col(j) /= s;
			else M.col(j).setZero();
		}
	};
	auto residual = [](const MatrixXd &M, const MatrixXd &basis) -> double {
		if (M.cols() == 0) return 0.0;
		ColPivHouseholderQR<MatrixXd> qr;
		qr.setThreshold(1e-11);
		qr.compute(basis);
		const intptr_t r = basis.cols() > 0 ? qr.rank() : 0;
		MatrixXd Q = M;
		if (basis.cols() > 0) Q.applyOnTheLeft(qr.householderQ().adjoint());
		return Q.bottomRows(M.rows() - r).colwise().norm().maxCoeff();
	};

	if (A.cols() == 0) return true;
	if (B.cols() == 0) return A.isZero(0.0);
	MatrixXd Bs = B;
	scale(Bs, false);
	MatrixXd one = MatrixXd::Constant(n, 1, 1.0 / std::sqrt((double) n));
	const bool constant = residual(one, Bs) < tol;
	scale(A, constant);
	scale(B, constant);
	return residual(A, B) < tol;
}

static Eigen::MatrixXd fixed_design(const Model &m)
{
	Eigen::Map<const Matrix<double>> X(m.X.data(), m.X.nrow(), m.X.ncol());
	return X.leftCols(m.nfixed);
}

// The whole design of a GAM: the parametric columns and those of the smooths.
static Eigen::MatrixXd full_design(const Model &m)
{
	Eigen::Map<const Matrix<double>> X(m.X.data(), m.X.nrow(), m.X.ncol());
	return X;
}

// Whether the factors of the fixed parts of two models with the same terms have
// the same contrasts (treatment or sum). The choice of the reference level is
// not concerned: it changes no determinant, hence no REML criterion.
static bool same_contrasts(const Model &a, const Model &b)
{
	for (auto &va : a.variable_info)
		for (auto &vb : b.variable_info)
			if (va.name == vb.name && va.numeric == vb.numeric && va.sum_contrasts != vb.sum_contrasts) return false;
	return true;
}

static bool same_offset(const Model &a, const Model &b, const Formula &fa, const Formula &fb)
{
	if (a.offset.empty() && b.offset.empty()) return fa.offset == fb.offset;
	if (a.offset.size() != a.nobs || b.offset.size() != b.nobs || !aligned(a, b)) return fa.offset == fb.offset;
	for (intptr_t i = 0; i < a.nobs; i++)
		if (!same_value(a.offset[i], b.offset[i])) return false;
	return true;
}

// Is the fixed part of `small` contained in that of `large`? From the column
// spaces of their design matrices when both are there (exact = true), from the
// terms of the formulas otherwise.
static bool fixed_part_nested(const Model &small, const Model &large, const Formula &fs, const Formula &fl, bool &exact)
{
	exact = has_design(small) && has_design(large) && aligned(small, large);
	if (exact) return spanned_by(fixed_design(small), fixed_design(large));
	return !(fs.intercept && !fl.intercept) && fixed_terms_subset(fs.fixed, fl.fixed);
}

// Number of variances and covariances of the random effects.
static intptr_t covariance_parameters(const Model &m)
{
	intptr_t k = 0;
	for (intptr_t i = 0; i < m.random_effects.size(); i++)
	{
		intptr_t q = m.random_effects[i].term_names.size();
		k += q * (q + 1) / 2;
	}
	return k;
}

// Whether the design of every random term of a model is stored.
static bool has_random_design(const Model &m)
{
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		const auto &re = m.random_effects[g];
		if ((intptr_t) re.indices.size() != m.nobs || (intptr_t) re.Z_design.size() != m.nobs * re.nterms) return false;
	}
	return m.nobs > 0;
}

// The covariances that the random effects of a model can give to the
// observations, applied to pairs of vectors: entry (r, k) is u_r' M_k v_r,
// where u_r and v_r are the columns of U and V and M_k = Z (I ⊗ E_ij) Z' for
// each variance and covariance (i, j) of each term. The covariance of the
// observations is a combination of the M_k (and of the identity for a
// residual variance). The columns of a term are replaced by an orthonormal
// basis: a term (1 + x | g) gives the same covariances whatever the unit and
// the origin of x.
static Eigen::MatrixXd covariance_forms(const Model &m, const Eigen::MatrixXd &U, const Eigen::MatrixXd &V)
{
	using namespace Eigen;
	std::vector<VectorXd> columns;
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		const auto &re = m.random_effects[g];
		MatrixXd Z = Map<const Eigen::Matrix<double, Dynamic, Dynamic, RowMajor>>(re.Z_design.data(), m.nobs, re.nterms);
		for (intptr_t j = 0; j < Z.cols(); j++)
			if (const double s = Z.col(j).norm(); s > 0) Z.col(j) /= s;
		ColPivHouseholderQR<MatrixXd> qr;
		qr.setThreshold(1e-11);
		qr.compute(Z);
		const intptr_t q = qr.rank();
		const MatrixXd Q = qr.householderQ() * MatrixXd::Identity(m.nobs, q);
		// Per level: sums of u_i z_ij and v_i z_ij.
		std::vector<MatrixXd> zu((size_t) q), zv((size_t) q);
		for (intptr_t j = 0; j < q; j++)
		{
			auto &a = zu[(size_t) j] = MatrixXd::Zero(re.nlevels, U.cols());
			auto &b = zv[(size_t) j] = MatrixXd::Zero(re.nlevels, V.cols());
			for (intptr_t i = 0; i < m.nobs; i++)
			{
				a.row(re.indices[(size_t) i]) += Q(i, j) * U.row(i);
				b.row(re.indices[(size_t) i]) += Q(i, j) * V.row(i);
			}
		}
		for (intptr_t j = 0; j < q; j++)
			for (intptr_t k = 0; k <= j; k++)
			{
				const auto &uj = zu[(size_t) j], &uk = zu[(size_t) k], &vj = zv[(size_t) j], &vk = zv[(size_t) k];
				columns.push_back((uj.cwiseProduct(vk) + uk.cwiseProduct(vj)).colwise().sum().transpose());
			}
	}
	MatrixXd out(U.cols(), (intptr_t) columns.size());
	for (size_t k = 0; k < columns.size(); k++) out.col((intptr_t) k) = columns[k];
	return out;
}

// Whether the random part of `small` is certainly not contained in that of
// `large`: one of its covariances is not a combination of those of `large`,
// for any value of its variances (external audit of 2026-12-26, finding 07).
// The matrices are compared through their values at random pairs of vectors,
// more of them than matrices: a matrix outside the space spanned by the others
// is found with probability 1. False also when the question remains open: the
// designs are not stored, or the covariances are combinations of the others,
// but perhaps with negative variances.
static bool random_part_not_nested(const Model &small, const Model &large)
{
	using namespace Eigen;
	if (!has_random_design(small) || !has_random_design(large) || !aligned(small, large)) return false;
	const intptr_t pairs = 2 * (covariance_parameters(small) + covariance_parameters(large)) + 10;
	std::mt19937_64 engine(20261226);   // the same vectors on every platform: the engine is specified by the standard
	auto random = [&]() {
		MatrixXd M(small.nobs, pairs);
		for (intptr_t j = 0; j < pairs; j++)
			for (intptr_t i = 0; i < small.nobs; i++) M(i, j) = (double) (engine() >> 11) * 0x1.0p-52 - 1.0;
		return M;
	};
	const MatrixXd U = random(), V = random();
	const MatrixXd A = covariance_forms(small, U, V), L = covariance_forms(large, U, V);
	MatrixXd B(pairs, L.cols() + 1);
	B << L, U.cwiseProduct(V).colwise().sum().transpose();
	return A.cols() > 0 && !spanned_by(A, B);
}

static bool has_random_smooth(const Model &m)
{
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		if (m.smooth_terms[i].is_random_smooth()) return true;
	return false;
}

// What identifies a smooth of a model among those of another model of the same
// data: its variables and its basis.
static std::string smooth_key(const Model::SmoothResult &s)
{
	return str(s.basis) + "(" + str(s.variable) + "|" + str(s.by) + "|" + str(s.difference_from) + "|" + str(s.factor)
	       + ")k" + std::to_string(s.k);
}


// Whether the likelihood of a family is a probability (counts and 0/1
// responses) and not a density. The log-likelihoods, AIC and BIC of a model
// of each kind are not on the same scale, even for the same response: a
// density depends on the unit of the response and a probability does not
// (external review of the manual, 2026-12-20). Two families of the same kind
// (Gaussian and Student t, Poisson and negative binomial) are compared with
// AIC as before. The same holds for the WAIC, LOO-IC and marginal likelihoods
// of Bayesian models (external audit of 2026-12-26, finding 01).
static bool discrete_family(const String &family)
{
	return family == "binomial" || family == "poisson" || family == "negbin";
}


// Warn (and return false) when the models do not all predict the same response.
static bool check_same_response(const std::vector<const Model *> &models, std::vector<String> &warnings)
{
	auto first = model_response(*models[0]);
	std::string list = std::string(first.data(), (size_t) first.size());
	bool same = true;
	for (size_t i = 1; i < models.size(); i++)
	{
		auto r = model_response(*models[i]);
		if (r != first)
		{
			if (same || list.find(std::string(r.data(), (size_t) r.size())) == std::string::npos)
				list += ", " + std::string(r.data(), (size_t) r.size());
			same = false;
		}
	}
	if (!same)
		warnings.push_back(String(("The models predict different responses (" + list + "). Their likelihoods, "
		                           "information criteria and tests are not comparable: compare only models of the same response.").c_str()));
	return same;
}


// Whether a REML fit can be refitted by ML from the data stored with it: a
// frequentist Gaussian mixed model fitted in this session (its response,
// design matrix and random-effects designs are not all saved with an
// analysis).
static bool can_refit_ml(const Model &m)
{
	if (!m.is_gaussian() || !m.has_random_effects() || !m.is_frequentist()) return false;
	if (m.y.size() != m.nobs || m.X.ndim() != 2 || m.X.nrow() != m.nobs || m.X.ncol() != m.nfixed) return false;
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		const auto &re = m.random_effects[g];
		if ((intptr_t) re.indices.size() != m.nobs || (intptr_t) re.Z_design.size() != m.nobs * re.nterms
		    || re.nlevels < 2)
			return false;
	}
	return true;
}

// The same model fitted by ML (from the data and design stored with the fit).
static Model refit_ml(const Model &m)
{
	std::vector<GroupingInfo> groups;
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		const auto &re = m.random_effects[g];
		GroupingInfo gi;
		gi.name = re.group_name;
		gi.levels = re.level_names;
		gi.indices = re.indices;
		gi.nlevels = re.nlevels;
		gi.nterms = re.nterms;
		gi.term_names = re.term_names;
		gi.Z_design = re.Z_design;
		groups.push_back(std::move(gi));
	}
	Model r = mixed_model(m.y, m.X, groups, Family::gaussian(), nullptr, nullptr, &m.coef_names, 200, m.offset,
	                      nullptr, Method::ML);
	r.formula = m.formula;
	r.label = m.label;
	r.coef_names = m.coef_names;
	return r;
}

// ── ML scores of models with smooth terms (fix batch 28) ────────────
//
// Models with smooth terms are compared as itsadug's compareML compares two
// models fitted by mgcv with method = "ML" (itsadug 2.4.1, by Jacolien van
// Rij, Martijn Wieling, R. Harald Baayen and Hedderik van Rijn; GNU GPL
// version 2 or later; https://CRAN.R-project.org/package=itsadug; its rule
// read in the source of compareML, adapted here under the GNU GPL version 3 or
// later, which its licence allows): the scores are mgcv's m$gcv.ubre, the
// negative log marginal likelihood (lower is better); the degrees of freedom
// of a model are its number of smoothing parameters, of parametric
// coefficients and the sum of the null-space dimensions of its smooths
// (mgcv's null.space.dim, after the centring constraint: Phonometrica's
// SmoothResult::free_dim); when the counts differ by at least 0.5 and the
// model with more of them has the lower score, the test is
//   χ² = 2 (score_simpler − score_larger) on |df_larger − df_simpler| df;
// when the counts are equal, or the larger model has the higher score, no
// test: the model with the lower score, or the simpler one, is preferred.
// compareML neither checks that the models are nested, nor that they were
// fitted to the same rows, nor that their AR(1) coefficients are the same;
// compare() does (see anova_compare).

// A model that can take part in a comparison of ML scores: frequentist, and
// without random effects (1 | g) (a GAM's random effects are smooths).
static bool score_model(const Model &m)
{
	return m.is_frequentist() && !m.has_random_effects();
}

// The ML score of a model: that of the smoothing criterion for a GAM fitted
// by ML, −loglik for a model without smooth terms (its ML score: no penalty,
// no integral). NaN otherwise.
static double ml_score(const Model &m)
{
	if (!m.has_smooth_terms()) return -m.loglik;
	return m.smoothing_by_ml() ? m.smoothing_score : std::numeric_limits<double>::quiet_NaN();
}

// compareML's degrees of freedom: smoothing parameters + parametric
// coefficients (Model::nfixed of a GAM) + null-space dimensions of the
// smooths. NaN if a smooth has no recorded null-space dimension (a model
// saved by an earlier version).
static double ml_score_df(const Model &m)
{
	intptr_t k = m.smooth_log_lambda.size() + m.nfixed;
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		const auto &st = m.smooth_terms[i];
		if (st.free_dim < 0) return std::numeric_limits<double>::quiet_NaN();
		k += st.free_dim;
	}
	return (double) k;
}

// The AR(1) coefficient of a model (0 without AR(1) residuals).
static double ar_rho(const Model &m)
{
	return m.has_ar() ? m.ar.rho : 0.0;
}

// The pairs of observations that follow each other in an AR(1) series of a
// model, each pair in either order (a series read backwards has the same
// correlations), sorted. The observations are named by their rows in the table
// (by_row), or by their positions in the fit.
static std::vector<std::pair<intptr_t, intptr_t>> ar_neighbors(const Model &m, bool by_row)
{
	std::vector<char> start((size_t) m.nobs, 0);
	for (auto i : m.ar_starts) if (i >= 0 && i < m.nobs) start[(size_t) i] = 1;
	auto name = [&](intptr_t i) { return by_row ? m.source_rows[(size_t) i] : i; };
	std::vector<std::pair<intptr_t, intptr_t>> out;
	for (intptr_t i = 1; i < m.nobs; i++)
		if (!start[(size_t) i]) out.push_back(std::minmax(name(i - 1), name(i)));
	std::sort(out.begin(), out.end());
	return out;
}

// Whether two models of the same observations with the same AR(1) coefficient
// have the same covariance of the residuals. The correlation of two residuals
// is rho^d, d their distance in their series: it is the same in the two models
// when the same observations follow each other. Otherwise the models are not
// nested, whatever their terms (external audit of 2026-12-26, finding 06).
static bool same_ar_series(const Model &a, const Model &b)
{
	if (ar_rho(a) == 0.0 && ar_rho(b) == 0.0) return true;
	const bool by_row = same_table(a, b);
	return ar_neighbors(a, by_row) == ar_neighbors(b, by_row);
}

// Whether AIC and BIC count the EDF of a GAM without the correction for the uncertainty of its smoothing parameters, as
// in the analyses saved by versions up to 1.0.0. The EDF of a term whose smoothing parameter is not on a bound is not
// a whole number, and its correction is then positive.
static bool uncorrected_criteria(const Model &m)
{
	if (!m.has_smooth_terms() || m.is_bayesian() || m.smoothing_by_gcv()) return false;
	double k = (double) m.nfixed + (m.family == "student" ? 2 : (m.is_gaussian() || m.is_negbin() || m.is_beta()) ? 1 : 0)
	           + (m.has_ar() && m.ar.estimate ? 1 : 0);
	bool active = false;
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		const double edf = m.smooth_terms[i].edf;
		k += edf;
		if (std::abs(edf - std::round(edf)) > 0.001) active = true;
	}
	return active && std::abs(m.criterion_parameters() - k) < 1e-6;
}

const char *lrt_status_text(LrtStatus status)
{
	switch (status)
	{
	case LrtStatus::SameModel:         return "the same model";
	case LrtStatus::NotNested:         return "not nested";
	case LrtStatus::DifferentOffsets:  return "different offsets";
	case LrtStatus::DifferentFamilies: return "different families";
	case LrtStatus::SmoothTerms:       return "smooth terms";
	case LrtStatus::WorseFit:          return "the larger model fits worse";
	case LrtStatus::NoLogLik:          return "no log-likelihood";
	case LrtStatus::NotComparable:     return "not comparable";
	case LrtStatus::EqualDf:           return "the same degrees of freedom";
	case LrtStatus::WorseScore:        return "the larger model has the worse ML score";
	case LrtStatus::DifferentRho:      return "different AR(1) coefficients";
	case LrtStatus::DifferentSeries:   return "different AR(1) series";
	case LrtStatus::DifferentQuadrature: return "different approximations of the likelihood";
	case LrtStatus::Tested:            break;
	}
	return "";
}

bool AnovaResult::has_tests() const
{
	return std::any_of(pairs.begin(), pairs.end(), [](const AnovaPair &p) { return p.status == LrtStatus::Tested; });
}

AnovaResult anova_compare(const std::vector<const Model *> &models,
                          const std::vector<int> &labels)
{
	AnovaResult result;

	if (models.size() < 2) return result;

	// All models must be frequentist (the scripting layer's generic compare()
	// dispatches Bayesian models to bayesian_compare instead).
	for (size_t i = 0; i < models.size(); i++)
	{
		if (models[i]->is_bayesian())
			throw error("anova_compare() is for frequentist models. "
			            "Use bayesian_compare() for Bayesian models");
	}

	const std::vector<int> lbl = display_labels(models.size(), labels);

	// The same response and the same observations? Otherwise the criteria are
	// given as they are, and nothing is compared.
	result.same_response = check_same_response(models, result.warnings);
	if (result.same_response)
	{
		result.data_message = data_difference(models, lbl);
		result.same_data = result.data_message.empty();
		if (!result.same_data) result.warnings.push_back(result.data_message);
	}

	// REML fits (audit A3a-F4). ML and REML log-likelihoods are not on the
	// same scale, and REML criteria of models whose fixed effects differ are
	// not comparable either (the "restriction" depends on X: each REML
	// criterion is the likelihood of a different transformed dataset). A set
	// of REML fits with the same fixed effects is compared by its REML
	// criteria, which is valid (and is what comparing random-effects
	// structures by REML means). Otherwise every REML fit is refitted by ML,
	// and the comparison is made on the ML fits. (lme4's anova() refits every
	// REML fit by default, with the message "refitting model(s) with ML
	// (instead of REML)", also when the fixed effects are the same;
	// Phonometrica refits only when they differ.)
	//
	// GAMs are not concerned: their method is the criterion that selected
	// the smoothing parameters (REML by default since audit A4-F4, or GCV),
	// and their log-likelihood is the ordinary one at the penalized fit,
	// whatever the criterion; they are compared as ML fits, as GAMs fitted
	// by GCV were.
	std::vector<Model> refits;
	refits.reserve(models.size());
	std::vector<const Model *> use = models;
	auto restricted = [&](size_t i) { return models[i]->method == Method::REML && models[i]->smooth_terms.empty(); };
	if (result.comparable())
	{
		int n_ml = 0, n_reml = 0;
		for (size_t i = 0; i < models.size(); i++) {
			if (restricted(i)) n_reml++;
			else n_ml++;
		}
		bool refit = n_ml > 0 && n_reml > 0, coded_differently = false;
		if (n_reml > 0 && !refit)
		{
			// All-REML set: are the fixed effects identical across models?
			auto first_formula = Formula::parse(models[0]->formula);
			for (size_t i = 1; i < models.size() && !refit; i++) {
				auto fi = Formula::parse(models[i]->formula);
				bool same_fixed = (first_formula.intercept == fi.intercept)
				                  && (first_formula.fixed.size() == fi.fixed.size())
				                  && fixed_terms_subset(first_formula.fixed, fi.fixed)
				                  && fixed_terms_subset(fi.fixed, first_formula.fixed);
				// The same terms with other contrasts: the design is X T, and the REML
				// criterion changes by the constant log |det T|.
				if (same_fixed && !same_contrasts(*models[0], *models[i])) coded_differently = true;
				if (!same_fixed || coded_differently) refit = true;
			}
		}
		if (refit)
		{
			std::string which;
			for (size_t i = 0; i < models.size(); i++)
			{
				if (!restricted(i)) continue;
				const Model &m = *models[i];
				if (!can_refit_ml(m))
				{
					throw error("Model % was fitted by restricted maximum likelihood (REML), and REML criteria cannot "
					            "be compared between models whose %, nor with maximum-likelihood "
					            "fits. It cannot be refitted by ML here because its data are not stored with it (a "
					            "model loaded from a saved analysis): refit it with fit_method = \"ML\" (in the "
					            "analysis view: Maximum likelihood) and compare again.", lbl[i],
					            coded_differently ? "factors are coded by different contrasts" : "fixed effects differ");
				}
				refits.push_back(refit_ml(m));
				use[i] = &refits.back();
				if (!which.empty()) which += ", ";
				which += std::to_string(lbl[i]);
			}
			const bool several = which.find(',') != std::string::npos;
			result.notes.push_back(String(("Model" + std::string(several ? "s " : " ") + which + (several ? " were" : " was")
				+ " fitted by restricted maximum likelihood (REML) and " + (several ? "were" : "was")
				+ " refitted by maximum likelihood (ML) for this comparison, as lme4's anova() does: REML criteria "
				+ (coded_differently ? "are not comparable between models whose factors are coded by different contrasts"
				                     : "are not comparable between models whose fixed effects differ")
				+ ", nor with ML log-likelihoods. The table shows the ML fits; the models themselves are unchanged.").c_str()));
		}
		else if (n_reml > 0)
		{
			result.notes.push_back(String("The models were fitted by restricted maximum likelihood (REML) and have the "
			                              "same fixed effects: they are compared by their REML criteria."));
		}
	}

	// Models compared by their ML scores (fix batch 28): pairs of models
	// without random effects (1 | g), of the same family, at least one of them
	// with smooth terms. Their GAMs whose smoothing parameters were selected by
	// REML or GCV are refitted by ML (never compared by REML scores: the REML
	// criteria of models whose unpenalized parts differ are not comparable,
	// and their difference rejected a true null hypothesis in most simulations
	// of Sóskuthy 2021).
	auto score_pair = [&](size_t i, size_t j) {
		const Model &a = *models[i], &b = *models[j];
		return score_model(a) && score_model(b) && (a.has_smooth_terms() || b.has_smooth_terms())
		       && a.family == b.family && a.link == b.link;
	};
	std::vector<char> scored(models.size(), 0);
	for (size_t i = 0; i < models.size(); i++)
		for (size_t j = i + 1; j < models.size(); j++)
			if (score_pair(i, j)) scored[i] = scored[j] = 1;
	if (result.comparable())
	{
		std::vector<int> which;
		std::string criteria;
		bool reml = false, gcv = false;
		for (size_t i = 0; i < models.size(); i++)
		{
			const Model &m = *models[i];
			if (!scored[i] || !m.has_smooth_terms() || m.smoothing_by_ml()) continue;
			if (!m.gam_refit || m.y.size() != m.nobs || m.X.ndim() != 2 || m.X.nrow() != m.nobs)
			{
				throw error("Model % selected its smoothing parameters by %, and models with smooth terms are compared by "
				            "their ML scores. It cannot be refitted by ML here because the penalties of its smooths are not "
				            "stored with it (a model loaded from a saved analysis): refit it with fit_method = \"ML\" (in "
				            "the analysis view: ML) and compare again.", lbl[i], m.fit_method_name());
			}
			(m.smoothing_by_gcv() ? gcv : reml) = true;
			refits.push_back(refit_gam_ml(m));
			use[i] = &refits.back();
			which.push_back(lbl[i]);
		}
		if (!which.empty())
		{
			const bool several = which.size() > 1;
			criteria = reml && gcv ? "REML or GCV" : (reml ? "REML" : "GCV");
			result.notes.push_back(String((name_models(which) + (several ? " were" : " was")
				+ " fitted with smoothing parameters selected by " + criteria + " and " + (several ? "were" : "was")
				+ " refitted by ML for this comparison: models with smooth terms are compared by their ML scores, which "
				  "are comparable between models whose fixed effects differ, as itsadug's compareML does with models "
				  "fitted by ML. The table shows the ML fits; the models themselves are unchanged.").c_str()));
		}
	}

	// ── Order: number of parameters, then log-likelihood ─────────────

	std::vector<int> order(models.size());
	std::iota(order.begin(), order.end(), 0);
	auto sortable = [](double v) { return std::isfinite(v) ? v : -std::numeric_limits<double>::infinity(); };
	// Models compared by their ML scores, all of them: by compareML's degrees
	// of freedom first, so that the simpler model of each test comes first.
	const bool all_scored = std::all_of(scored.begin(), scored.end(), [](char c) { return c != 0; });
	std::stable_sort(order.begin(), order.end(), [&](int a, int b)
	{
		if (all_scored)
		{
			const double da = ml_score_df(*use[a]), db = ml_score_df(*use[b]);
			if (std::isfinite(da) && std::isfinite(db) && da != db) return da < db;
		}
		const double ka = use[a]->criterion_parameters(), kb = use[b]->criterion_parameters();
		if (ka != kb) return ka < kb;
		return sortable(use[a]->loglik) < sortable(use[b]->loglik);
	});

	// ── Fits that did not succeed ────────────────────────────────────
	{
		std::vector<int> no_loglik, not_converged;
		for (size_t i = 0; i < use.size(); i++)
		{
			if (!std::isfinite(use[i]->loglik)) no_loglik.push_back(lbl[i]);
			else if (!use[i]->converged) not_converged.push_back(lbl[i]);
		}
		if (!no_loglik.empty())
			result.warnings.push_back(String(name_models(no_loglik) + (no_loglik.size() == 1 ? " has" : " have")
			                                 + " no log-likelihood (the fit failed): there is nothing to compare."));
		if (!not_converged.empty())
			result.warnings.push_back(String(name_models(not_converged) + " did not converge: the log-likelihood may not be "
			                                 "the largest one, and the criteria and tests that use it may be wrong."));
	}

	// ── Build per-model rows ─────────────────────────────────────────

	result.rows.resize(order.size());

	for (size_t i = 0; i < order.size(); i++)
	{
		const auto *m = use[order[i]];
		auto &row = result.rows[i];

		row.original_index = order[i];
		row.npar = m->criterion_parameters();
		row.loglik = m->loglik;
		row.aic = m->aic;
		row.bic = m->bic;
		row.deviance = -2.0 * m->loglik;
		if (scored[(size_t) order[i]])
		{
			row.ml_score = ml_score(*m);
			row.ml_df = ml_score_df(*m);
		}
	}

	// ── Pairwise comparisons ─────────────────────────────────────────

	// The pairs each message is about.
	PairList families, family_kinds, offsets, not_nested, maybe_not_nested, same_size, same_model, worse, smooths, two_scales;
	// Two non-Gaussian mixed models, one fitted with the "quadrature" option and
	// the other with the Laplace approximation: the two log-likelihoods are
	// approximations of the same integral with different errors (the Laplace
	// one is 4.5 too high on the audit's 40 speakers with two binary rows), so
	// that their difference is not a likelihood ratio.
	PairList approximations;
	auto different_approximation = [](const Model &a, const Model &b) {
		auto mixed = [](const Model &m) { return m.has_random_effects() && !m.is_gaussian() && !m.is_bayesian(); };
		return mixed(a) && mixed(b) && (a.quadrature > 1) != (b.quadrature > 1);
	};
	PairList score_equal_df, score_worse, score_rho, score_series, score_unknown;
	bool score_tested = false;
	bool smooths_with_aic = false;   // a pair with smooths whose AIC can be compared
	bool variance_tested = false;
	// Two fits of one model can differ by the tolerance of their optimisers.
	auto noise = [](double dev) { return std::max(0.01, 1e-7 * std::abs(dev)); };

	for (size_t i = 0; i < order.size(); i++)
	{
		for (size_t j = i + 1; j < order.size(); j++)
		{
			const auto *ma = use[order[i]]; // simpler (or same complexity)
			const auto *mb = use[order[j]]; // more complex (or same complexity)
			// The models as they were fitted (the ML refits have the same
			// design, but not necessarily everything that was stored).
			const auto &oa = *models[order[i]], &ob = *models[order[j]];
			const int la = lbl[order[i]], lb = lbl[order[j]];

			AnovaPair pair;
			pair.index_a = (int)i;
			pair.index_b = (int)j;
			pair.df_diff = result.rows[j].npar - result.rows[i].npar;
			pair.chisq = std::numeric_limits<double>::quiet_NaN();
			pair.p_value = std::numeric_limits<double>::quiet_NaN();
			pair.nested = true;
			pair.same_scale = true;

			pair.status = [&]() -> LrtStatus {
				if (!result.comparable()) return LrtStatus::NotComparable;
				if (!std::isfinite(ma->loglik) || !std::isfinite(mb->loglik)) return LrtStatus::NoLogLik;
				if (ma->family != mb->family || ma->link != mb->link)
				{
					if (discrete_family(ma->family) != discrete_family(mb->family))
					{
						pair.same_scale = false;
						family_kinds.add(la, lb);
					}
					else
					{
						families.add(la, lb);
					}
					return LrtStatus::DifferentFamilies;
				}
				if (score_pair((size_t) order[i], (size_t) order[j]))
				{
					// ML scores (see "ML scores of models with smooth terms").
					pair.ml_scores = true;
					const AnovaRow &ra = result.rows[i], &rb = result.rows[j];
					// The simpler model by compareML's count comes first.
					if (ra.ml_df > rb.ml_df) std::swap(pair.index_a, pair.index_b);
					const AnovaRow &rs = result.rows[(size_t) pair.index_a], &rl = result.rows[(size_t) pair.index_b];
					const Model &ms = *use[(size_t) rs.original_index], &ml = *use[(size_t) rl.original_index];
					const Model &os = *models[(size_t) rs.original_index], &ol = *models[(size_t) rl.original_index];
					const int ls = lbl[(size_t) rs.original_index], ll = lbl[(size_t) rl.original_index];
					pair.df_diff = rl.ml_df - rs.ml_df;
					if (!std::isfinite(rs.ml_score) || !std::isfinite(rl.ml_score) || !std::isfinite(pair.df_diff))
					{
						score_unknown.add(ls, ll);
						return LrtStatus::NoLogLik;
					}
					if (ar_rho(ms) != ar_rho(ml))
					{
						score_rho.add(ls, ll);
						return LrtStatus::DifferentRho;
					}
					if (!same_ar_series(ms, ml))
					{
						score_series.add(ls, ll);
						return LrtStatus::DifferentSeries;
					}
					Formula fs, fl;
					bool parsed = true;
					try
					{
						fs = Formula::parse(ms.formula);
						fl = Formula::parse(ml.formula);
					}
					catch (...)
					{
						parsed = false;
					}
					if (parsed && !same_offset(os, ol, fs, fl))
					{
						offsets.add(ls, ll);
						return LrtStatus::DifferentOffsets;
					}
					// Nesting: the column spaces of the whole designs (smooths
					// included) when both are stored, the terms otherwise.
					const bool exact = has_design(os) && has_design(ol) && aligned(os, ol);
					auto nested_in = [&](const Model &a, const Model &b, const Formula &fa, const Formula &fb) {
						if (exact) return spanned_by(full_design(a), full_design(b));
						return parsed && !(fa.intercept && !fb.intercept) && fixed_terms_subset(fa.fixed, fb.fixed)
						       && smooth_terms_subset(fa.smooth, fb.smooth);
					};
					const bool nested = nested_in(os, ol, fs, fl);
					if (std::abs(pair.df_diff) < 0.5)
					{
						const bool same = nested && nested_in(ol, os, fl, fs);
						if (same && std::abs(rs.ml_score - rl.ml_score) <= 1e-6 * (1.0 + std::abs(rs.ml_score)))
						{
							same_model.add(ls, ll);
							return LrtStatus::SameModel;
						}
						score_equal_df.add(ls, ll);
						return LrtStatus::EqualDf;
					}
					if (!nested && exact)
					{
						not_nested.add(ls, ll);
						return LrtStatus::NotNested;
					}
					pair.nested = nested;
					if (!(rl.ml_score < rs.ml_score))
					{
						score_worse.add(ls, ll);
						return LrtStatus::WorseScore;
					}
					if (!nested) maybe_not_nested.add(ls, ll);
					pair.chisq = 2.0 * (rs.ml_score - rl.ml_score);
					boost::math::chi_squared_distribution<double> dist(pair.df_diff);
					pair.p_value = boost::math::cdf(boost::math::complement(dist, pair.chisq));
					score_tested = true;
					return LrtStatus::Tested;
				}
				if (ma->has_smooth_terms() || mb->has_smooth_terms())
				{
					smooths.add(la, lb);
					if ((ma->has_random_effects() && has_random_smooth(*mb)) || (mb->has_random_effects() && has_random_smooth(*ma)))
					{
						pair.same_scale = false;
						two_scales.add(la, lb);
					}
					else
					{
						smooths_with_aic = true;
					}
					return LrtStatus::SmoothTerms;
				}

				Formula fa, fb;
				try
				{
					fa = Formula::parse(ma->formula);
					fb = Formula::parse(mb->formula);
				}
				catch (...)
				{
					pair.nested = false;
					maybe_not_nested.add(la, lb);
					return pair.df_diff > 0 ? LrtStatus::Tested : LrtStatus::NotNested;
				}
				if (!same_offset(oa, ob, fa, fb))
				{
					offsets.add(la, lb);
					return LrtStatus::DifferentOffsets;
				}
				if (different_approximation(*ma, *mb))
				{
					// Nor are their criteria ranked: no verdict in the report.
					pair.same_scale = false;
					approximations.add(la, lb);
					return LrtStatus::DifferentQuadrature;
				}

				bool exact = false;
				const bool fixed_ok = fixed_part_nested(oa, ob, fa, fb, exact);
				const bool random_ok = random_terms_subset(fa.random, fb.random);
				if (pair.df_diff == 0)
				{
					// As many parameters: one model written twice, or two models
					// of which neither contains the other.
					bool same = fixed_ok && random_ok && random_terms_subset(fb.random, fa.random)
					            && fixed_part_nested(ob, oa, fb, fa, exact);
					(same ? same_model : same_size).add(la, lb);
					return same ? LrtStatus::SameModel : LrtStatus::NotNested;
				}
				if ((!fixed_ok && exact) || (!random_ok && random_part_not_nested(oa, ob)))
				{
					not_nested.add(la, lb);
					return LrtStatus::NotNested;
				}
				pair.nested = fixed_ok && random_ok;

				const double drop = -2.0 * (mb->loglik - ma->loglik);
				if (drop > noise(2.0 * mb->loglik))
				{
					(pair.nested ? worse : not_nested).add(la, lb);
					return pair.nested ? LrtStatus::WorseFit : LrtStatus::NotNested;
				}
				if (!pair.nested) maybe_not_nested.add(la, lb);
				return LrtStatus::Tested;
			}();

			if (pair.status == LrtStatus::Tested && !pair.ml_scores)
			{
				// Below 0 only by rounding here (a variance estimated at 0).
				pair.chisq = std::max(2.0 * (mb->loglik - ma->loglik), 0.0);
				boost::math::chi_squared_distribution<double> dist(pair.df_diff);
				pair.p_value = boost::math::cdf(boost::math::complement(dist, pair.chisq));   // upper tail: no underflow to 0 (A2-F13)
				if (covariance_parameters(*mb) > covariance_parameters(*ma)) variance_tested = true;
			}

			result.pairs.push_back(pair);
		}
	}

	auto warn = [&](const PairList &pairs, const char *what) {
		if (!pairs.empty()) result.warnings.push_back(String(pairs.text + what));
	};
	{
		// GAMs of an analysis saved by an earlier version next to new ones: the old AIC is lower, by several units.
		std::vector<int> old;
		size_t gams = 0;
		for (size_t i = 0; i < use.size(); i++)
		{
			if (use[i]->has_smooth_terms()) gams++;
			if (uncorrected_criteria(*use[i])) old.push_back(lbl[i]);
		}
		if (!old.empty() && old.size() < gams)
			result.warnings.push_back(String(name_models(old) + (old.size() == 1 ? " was" : " were") + " fitted by an earlier "
				"version, whose AIC and BIC do not take the uncertainty of the smoothing parameters into account: they are too "
				"low next to those of the other models. Fit " + (old.size() == 1 ? "it" : "them") + " again to compare the models."));
	}
	warn(families, " have different families: no likelihood ratio test is given. Compare them with AIC.");
	warn(family_kinds, " have families for different kinds of responses: the likelihood of a model for counts or for a 0/1 "
	                   "response is a probability, and that of a model for a continuous response is a density, so that "
	                   "their AIC and BIC are not on the same scale. No likelihood ratio test is given, and the criteria "
	                   "do not compare these models.");
	warn(offsets, " have different offsets: no likelihood ratio test is given. Compare them with AIC.");
	warn(approximations, " were fitted with different approximations of the likelihood (quadrature for one, the Laplace "
	                     "approximation for the other): their log-likelihoods, AIC and BIC are not on the same scale, and no "
	                     "likelihood ratio test is given. Fit both models with the same number of quadrature nodes.");
	warn(not_nested, " are not nested (neither contains the other): no likelihood ratio test is given. Compare them with AIC.");
	warn(same_size, " have the same number of parameters but different terms, so they are not nested: no likelihood ratio "
	                "test is given. Compare them with AIC.");
	warn(maybe_not_nested, " do not appear to be nested (the terms of the simpler model are not all in the larger one). The "
	                       "likelihood ratio test is valid only for nested models: otherwise, compare them with AIC.");
	warn(worse, " are nested, but the larger model has the lower log-likelihood: one of the two fits did not reach its "
	            "maximum, and no likelihood ratio test is given.");
	warn(two_scales, ": the log-likelihood of a GAM with random smooths is conditional on them, that of a mixed model is "
	                 "not, so that their AIC and BIC are not on the same scale. Write both models in the same way.");

	if (!smooths.empty())
		result.notes.push_back(String(smooths.text + std::string(": no likelihood ratio test is given between a model with "
			"smooth terms and a mixed model: the chi-squared distribution does not hold for them. ") + (smooths_with_aic ?
			"Compare them with AIC, which counts the effective degrees of freedom, and see" : "See") + " the tests of the "
			"smooth terms in the summaries."));
	warn(score_rho, " have AR(1) residuals with different coefficients rho: their ML scores are given, but they are not "
	                "nested and are not tested. Fit both with the same rho to compare them.");
	warn(score_series, " have AR(1) residuals in different series, or in series sorted differently: their ML scores are given, "
	                   "but they are not nested and are not tested. Fit both with the same series and time columns to compare "
	                   "them.");
	warn(score_unknown, ": the ML score or its degrees of freedom of a model are not known (a model saved by an earlier "
	                    "version): fit it again to compare it.");
	if (!score_equal_df.empty())
		result.notes.push_back(String(score_equal_df.text + " have the same degrees of freedom (smoothing parameters and "
			"unpenalized coefficients): no test is given, as in itsadug's compareML. The model with the lower ML score "
			"fits better."));
	if (!score_worse.empty())
		result.notes.push_back(String(score_worse.text + ": the larger model has the worse (higher) ML score, so the "
			"simpler model is preferred and no test is given, as in itsadug's compareML."));
	if (score_tested)
		result.notes.push_back(String("Models with smooth terms are tested on their ML scores, as itsadug's compareML does: "
			"chi-square on twice the difference of the scores (the negative log marginal likelihoods of the ML fits), with "
			"as many degrees of freedom as the larger model has more smoothing parameters and unpenalized coefficients. The "
			"test is approximate, and conservative when a smooth term of the larger model is penalized to its null space "
			"or a random effect has a variance of zero (the null hypothesis is then on the boundary of the parameter space)."));
	if (!same_model.empty())
		result.notes.push_back(String(same_model.text + " are the same model."));
	if (variance_tested)
		result.notes.push_back("The test of a variance component is conservative, as in lme4: a variance cannot be negative, "
		                       "so its p-value is too large (about twice as large for a single variance).");

	return result;
}


// =====================================================================
// Bayesian model comparison
// =====================================================================

// Standard error of the difference between two sums of pointwise elpd, on the
// scale of the criterion (-2 elpd): 2 sqrt(n var_i(a_i - b_i)).
static double paired_se(const Array<double> &a, const Array<double> &b)
{
	const intptr_t n = a.size();
	double mean = 0;
	for (intptr_t k = 0; k < n; k++) mean += a[k] - b[k];
	mean /= n;
	double var = 0;
	for (intptr_t k = 0; k < n; k++)
	{
		const double d = (a[k] - b[k]) - mean;
		var += d * d;
	}
	var /= (n - 1); // sample variance
	return 2.0 * std::sqrt(static_cast<double>(n) * var);
}

// Can the marginal likelihoods of two models be divided? The part of a smooth
// that its penalty leaves free (its straight line) has a flat prior, which is
// not a density: each such direction multiplies the marginal likelihood by an
// arbitrary constant, which changes with the unit of the response and with
// the basis. It cancels between two models only when they have the same free
// parts, that is the same smooths with a free part (audit A6-F11).
static bool same_flat_priors(const Model &a, const Model &b)
{
	auto flat = [](const Model &m) {
		std::vector<std::string> keys;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			if (m.smooth_terms[i].flat_directions() != 0) keys.push_back(smooth_key(m.smooth_terms[i]));
		std::sort(keys.begin(), keys.end());
		return keys;
	};
	return flat(a) == flat(b);
}

// Grouping factors of the random effects and random smooths of a model.
static std::vector<std::string> grouping_factors(const Model &m)
{
	std::vector<std::string> out;
	auto add = [&](const std::string &g) { if (std::find(out.begin(), out.end(), g) == out.end()) out.push_back(g); };
	for (intptr_t i = 0; i < m.random_effects.size(); i++) add(str(m.random_effects[i].group_name));
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto &s = m.smooth_terms[i];
		if (s.is_random_smooth()) add(str(s.is_factor_smooth() ? s.factor : s.variable));
	}
	return out;
}

// Do two models with random effects differ in the part that describes the
// population (fixed effects, smooths other than the random ones)?
static bool population_parts_differ(const Model &a, const Model &b)
{
	auto smooths = [](const Model &m) {
		std::vector<std::string> keys;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			if (!m.smooth_terms[i].is_random_smooth()) keys.push_back(smooth_key(m.smooth_terms[i]));
		std::sort(keys.begin(), keys.end());
		return keys;
	};
	if (smooths(a) != smooths(b)) return true;
	try
	{
		auto fa = Formula::parse(a.formula), fb = Formula::parse(b.formula);
		bool exact = false;
		return !(fixed_part_nested(a, b, fa, fb, exact) && fixed_part_nested(b, a, fb, fa, exact));
	}
	catch (...)
	{
		return false;
	}
}

// Whether the Monte Carlo error of a log Bayes factor (fix batch 24) could
// change how it reads: its sign, or the class of Kass & Raftery (1995) that
// the Comparison tab gives (|log BF| = 1, 3, 5), lies within two standard
// errors; or the error is unknown. Nothing below 0.01, the precision at which
// it is printed.
static bool bayes_factor_error_matters(double log_bf, double se)
{
	if (std::isnan(log_bf) || std::isnan(se)) return false;
	if (!std::isfinite(se)) return true;
	if (se < 0.01) return false;
	for (double b : {-5.0, -3.0, -1.0, 0.0, 1.0, 3.0, 5.0})
		if (std::abs(log_bf - b) < 2.0 * se) return true;
	return false;
}

// Whether the Monte Carlo error of a difference of LOO-IC could change the way
// it reads: it is not small beside the standard error that the difference is
// judged against (`se`), nor by itself.
static bool loo_error_matters(double se, double error)
{
	return error > 1.0 && !(error < 0.25 * se);
}

BayesianCompareResult bayesian_compare(const std::vector<const Model *> &models,
                                       const std::vector<int> &labels)
{
	BayesianCompareResult result;

	if (models.size() < 2) return result;

	// All models must be Bayesian.
	for (size_t i = 0; i < models.size(); i++)
	{
		if (!models[i]->is_bayesian())
			throw error("bayesian_compare() requires all models to be Bayesian. "
			            "Use anova_compare() for frequentist models");
	}

	const std::vector<int> lbl = display_labels(models.size(), labels);

	// ── Pre-flight checks ────────────────────────────────────────────

	result.same_response = check_same_response(models, result.warnings);
	if (result.same_response)
	{
		result.data_message = data_difference(models, lbl);
		result.same_data = result.data_message.empty();
		if (!result.same_data) result.warnings.push_back(result.data_message);
	}

	std::vector<int> no_waic, no_marginal, not_converged;
	result.has_loo = true;
	for (size_t i = 0; i < models.size(); i++)
	{
		if (std::isnan(models[i]->waic)) no_waic.push_back(lbl[i]);
		if (!std::isfinite(models[i]->log_marginal)) no_marginal.push_back(lbl[i]);
		if (!models[i]->converged) not_converged.push_back(lbl[i]);
		if (std::isnan(models[i]->loo_ic)) result.has_loo = false;
	}
	if (!no_waic.empty())
		result.warnings.push_back(String(name_models(no_waic) + (no_waic.size() == 1 ? " has" : " have") + " no WAIC: it could "
		                                 "not be computed."));
	if (!not_converged.empty())
		result.warnings.push_back(String(name_models(not_converged) + " did not converge: the criteria may be wrong."));

	// ── Build index array sorted by WAIC ascending (best first) ──────

	// Models of counts or 0/1 responses and models of continuous responses are
	// not ranked together: they stay in the order of the caller.
	const bool same_scale = std::all_of(models.begin(), models.end(), [&](const Model *m) {
		return discrete_family(m->family) == discrete_family(models[0]->family);
	});
	std::vector<int> order(models.size());
	std::iota(order.begin(), order.end(), 0);
	if (same_scale) std::stable_sort(order.begin(), order.end(), [&](int a, int b)
	{
		double wa = std::isnan(models[a]->waic) ? 1e300 : models[a]->waic;
		double wb = std::isnan(models[b]->waic) ? 1e300 : models[b]->waic;
		return wa < wb;
	});

	// ── Build per-model rows ─────────────────────────────────────────

	result.rows.resize(order.size());
	std::vector<int> row_of(models.size());   // row of each model of the caller

	for (size_t i = 0; i < order.size(); i++)
	{
		const auto *m = models[order[i]];
		auto &row = result.rows[i];

		row_of[order[i]] = (int) i;
		row.original_index = order[i];
		row.npar = m->criterion_parameters();
		row.loglik = m->loglik;
		row.log_marginal = m->log_marginal;
		row.waic = m->waic;
		row.p_waic = m->p_waic;
		row.lppd = m->lppd;
		row.loo_ic = m->loo_ic;
		row.p_loo = m->p_loo;
	}

	// ── Pairwise comparisons, in the order of the caller ─────────────

	const double nan = std::numeric_limits<double>::quiet_NaN();
	PairList flat_priors, family_kinds;
	std::vector<std::string> uncertain_bf;   // pairs whose Bayes factor could read otherwise
	std::vector<std::string> uncertain_loo;  // and those whose difference of LOO-IC could
	std::vector<std::string> groups;   // of the models whose population parts differ
	bool approximate_waic = false, approximate_loo = false;

	for (size_t i = 0; i < models.size(); i++)
	{
		for (size_t j = i + 1; j < models.size(); j++)
		{
			const Model &ma = *models[i], &mb = *models[j];
			const intptr_t n = ma.nobs;

			WaicPair pair;
			pair.index_a = row_of[i];
			pair.index_b = row_of[j];
			pair.delta_waic = pair.se_diff = pair.delta_loo = pair.se_loo_diff = pair.log_bf = pair.se_log_bf = nan;
			pair.se_is_approximate = pair.se_loo_is_approximate = false;
			pair.same_scale = discrete_family(ma.family) == discrete_family(mb.family);
			if (result.comparable() && !pair.same_scale) family_kinds.add(lbl[i], lbl[j]);
			if (!result.comparable() || !pair.same_scale)
			{
				result.pairs.push_back(pair);
				continue;
			}

			// Conservative SE ignoring the correlation, without pointwise values
			// (NaN when an SE is not known).
			auto separate_se = [](double se_a, double se_b) { return std::sqrt(se_a * se_a + se_b * se_b); };

			// ── ΔWAIC ──────────────────────────────────────────
			if (!std::isnan(ma.waic) && !std::isnan(mb.waic))
			{
				pair.delta_waic = ma.waic - mb.waic;
				pair.se_is_approximate = !(ma.elpd_i.size() == n && mb.elpd_i.size() == n);
				pair.se_diff = pair.se_is_approximate ? separate_se(ma.se_waic, mb.se_waic) : paired_se(ma.elpd_i, mb.elpd_i);
				approximate_waic |= pair.se_is_approximate;
			}

			// ── ΔLOO-IC ────────────────────────────────────────
			if (!std::isnan(ma.loo_ic) && !std::isnan(mb.loo_ic))
			{
				pair.delta_loo = ma.loo_ic - mb.loo_ic;
				pair.se_loo_is_approximate = !(ma.elpd_loo_i.size() == n && mb.elpd_loo_i.size() == n);
				pair.se_loo_diff = pair.se_loo_is_approximate ? separate_se(ma.se_loo, mb.se_loo)
				                                              : paired_se(ma.elpd_loo_i, mb.elpd_loo_i);
				approximate_loo |= pair.se_loo_is_approximate;
				auto known = [](double se) { return std::isnan(se) ? 0.0 : se; };
				const double error = separate_se(known(ma.mcse_loo), known(mb.mcse_loo));
				if (loo_error_matters(pair.se_loo_diff, error))
					uncertain_loo.push_back(std::to_string(lbl[i]) + " vs " + std::to_string(lbl[j]) + fmt(" (SE %.1f)", error));
			}

			// ── Bayes factor ───────────────────────────────────
			if (std::isfinite(ma.log_marginal) && std::isfinite(mb.log_marginal))
			{
				if (same_flat_priors(ma, mb))
				{
					pair.log_bf = ma.log_marginal - mb.log_marginal;
					auto known = [](double se) { return std::isnan(se) ? 0.0 : se; };
					pair.se_log_bf = separate_se(known(ma.log_marginal_se), known(mb.log_marginal_se));
					result.has_bayes_factors = true;
					if (bayes_factor_error_matters(pair.log_bf, pair.se_log_bf))
						uncertain_bf.push_back(std::to_string(lbl[i]) + " vs " + std::to_string(lbl[j])
						                       + (std::isfinite(pair.se_log_bf) ? fmt(" (SE %.2f)", pair.se_log_bf) : " (SE unknown)"));
				}
				else
				{
					flat_priors.add(lbl[i], lbl[j]);
				}
			}

			// ── What the criteria are about (audit A6-F10) ─────
			auto ga = grouping_factors(ma), gb = grouping_factors(mb);
			if (!ga.empty() && !gb.empty() && population_parts_differ(ma, mb))
			{
				for (auto *set : {&ga, &gb})
					for (auto &g : *set)
						if (std::find(groups.begin(), groups.end(), g) == groups.end()) groups.push_back(g);
			}

			result.pairs.push_back(pair);
		}
	}

	// ── Notes ────────────────────────────────────────────────────────

	if (!flat_priors.empty())
		result.notes.push_back(String(flat_priors.text + " have no Bayes factor: the straight-line part of a smooth has a flat "
			"prior, and a factor between models that differ in it has no meaning. Compare them with LOO-IC."));
	auto join_pairs = [](const std::vector<std::string> &pairs) {
		std::string list;
		for (size_t k = 0; k < pairs.size(); k++) list += (k == 0 ? "" : k + 1 == pairs.size() ? " and " : ", ") + pairs[k];
		return list;
	};
	if (!uncertain_loo.empty())
		result.notes.push_back(String("The Monte Carlo error of the \u0394LOO-IC of " + join_pairs(uncertain_loo)
			+ " is not negligible: the LOO-IC of a model was computed by sampling, and its standard error does not include it."));
	if (!uncertain_bf.empty())
	{
		const std::string list = join_pairs(uncertain_bf);
		result.notes.push_back(String("The Monte Carlo error of the log BF of " + list + " could change "
			+ (uncertain_bf.size() == 1 ? "its" : "their") + " reading: the log marginal likelihoods were computed by sampling."));
	}
	if (result.comparable() && !no_marginal.empty())
		result.notes.push_back(String(name_models(no_marginal) + (no_marginal.size() == 1 ? " has" : " have") + " no log marginal "
			"likelihood (it could not be computed), hence no Bayes factor."));
	if (!groups.empty())
	{
		std::string list;
		for (auto &g : groups) list += (list.empty() ? "" : ", ") + g;
		result.notes.push_back(String("LOO-IC and WAIC are about new observations from the same groups (" + list + "): they hardly "
			"see a predictor that does not vary within a group. For such a predictor, look at its credible interval."));
	}

	if (!family_kinds.empty())
		result.warnings.push_back(String(family_kinds.text + " have families for different kinds of responses: the likelihood of a "
			"model for counts or for a 0/1 response is a probability, and that of a model for a continuous response is a density, "
			"so that their WAIC, LOO-IC and marginal likelihoods are not on the same scale. No difference and no Bayes factor "
			"are given, and the criteria do not compare these models."));

	// Warn if any pair used approximate SEs.
	if (approximate_waic)
		result.warnings.push_back("Some models lack per-observation elpd values (e.g. loaded from an older file). "
		                          "The SE of ΔWAIC is approximate (conservative, ignoring correlation). "
		                          "Refit these models to obtain the proper SE.");
	if (approximate_loo)
		result.warnings.push_back("Some models lack per-observation LOO elpd values. The SE of ΔLOO-IC is approximate.");

	return result;
}


// =====================================================================
// Text
// =====================================================================

LooDiagnostics loo_diagnostics(const Model &m)
{
	LooDiagnostics d;
	d.n = m.pareto_k.size();
	d.k_threshold = m.pareto_k_threshold;
	d.k_max = -std::numeric_limits<double>::infinity();
	for (intptr_t i = 0; i < m.pareto_k.size(); i++)
	{
		if (!(m.pareto_k[i] <= d.k_threshold)) d.k_above++;
		d.k_max = std::max(d.k_max, m.pareto_k[i]);
	}
	for (intptr_t i = 0; i < m.p_waic_i.size(); i++)
		if (m.p_waic_i[i] > 0.4) d.p_waic_above++;
	d.n_flagged_of = m.loo_flagged.size();
	for (intptr_t i = 0; i < m.loo_flagged.size(); i++)
		if (m.loo_flagged[i] != 0.0) d.flagged++;
	return d;
}

String format_log_marginal(const Model &m)
{
	std::string out = fmt("%.2f", m.log_marginal);
	if (std::isinf(m.log_marginal_se)) out += " (Monte Carlo error unknown)";
	else if (m.log_marginal_se >= 0.005) out += fmt(" (Monte Carlo SE %.2f)", m.log_marginal_se);
	return String(out);
}

String format_loo_diagnostics(const Model &m, const String &prefix)
{
	const auto d = loo_diagnostics(m);
	const std::string head = str(prefix);
	auto these = [](intptr_t n) { return n == 1 ? "this observation" : "these observations"; };
	std::string out;
	if (std::isfinite(m.loo_ic) && m.mcse_loo >= LOO_ERROR_SHOWN)
		out += head + fmt("Monte Carlo SE of LOO-IC: %.1f\n", m.mcse_loo);
	if (d.n > 0 && d.k_above == 0)
		out += head + fmt("Pareto k: all %ld observations below %.2f (good)\n", (long) d.n, d.k_threshold);
	else if (d.n > 0)
		out += head + fmt("Pareto k: %ld of %ld observations above %.2f (largest %.2f): LOO-IC may be unreliable, and so may "
		                  "WAIC. Look at %s.\n", (long) d.k_above, (long) d.n, d.k_threshold, d.k_max, these(d.k_above));
	else if (d.n_flagged_of > 0 && !std::isfinite(m.loo_ic))
		out += head + fmt("LOO-IC without draws: it could not be computed\n");
	else if (d.n_flagged_of > 0 && d.flagged == 0)
		out += head + fmt("LOO-IC without draws: no observation flagged (good)\n");
	else if (d.n_flagged_of > 0)
		out += head + fmt("LOO-IC without draws: %ld of %ld observations flagged: LOO-IC may be unreliable for %s. Look at "
		                  "%s.\n", (long) d.flagged, (long) d.n_flagged_of, d.flagged == 1 ? "it" : "them", these(d.flagged));
	const bool loo_good = std::isfinite(m.loo_ic) && ((d.n > 0 && d.k_above == 0) || (d.n_flagged_of > 0 && d.flagged == 0));
	if (d.p_waic_above > 0)
		out += head + fmt("p_WAIC: %ld of %ld observations above 0.4: WAIC may be unreliable%s.\n", (long) d.p_waic_above,
		                  (long) m.p_waic_i.size(), loo_good ? "; prefer LOO-IC" : "");
	return String(out);
}

// A number of parameters: whole, or with two decimals (effective degrees of
// freedom).
static std::string format_npar(double k)
{
	return k == std::round(k) ? fmt("%.0f", k) : fmt("%.2f", k);
}

static std::string format_p(double p)
{
	return p < 0.001 ? "< 0.001" : fmt("%.4f", p);
}

static std::string format_bayesian_comparison(const std::vector<const Model *> &models)
{
	std::string out;
	const auto result = bayesian_compare(models);
	if (!result.same_data) throw error(result.data_message);

	for (auto &note : result.notes) out += "Note: " + str(note) + "\n";
	for (auto &w : result.warnings) out += "Warning: " + str(w) + "\n";

	// Summary table.
	const bool show_marginal = result.has_bayes_factors;
	const bool show_waic = !std::isnan(models[0]->waic) || !std::isnan(models[1]->waic);
	const bool show_loo = !std::isnan(models[0]->loo_ic) || !std::isnan(models[1]->loo_ic);
	auto number = [](double v, int width, int decimals) {
		return std::isnan(v) ? fmt(" %*s", width, "--") : fmt(" %*.*f", width, decimals, v);
	};

	out += fmt("\n%-8s %6s %12s", "Model", "npar", "logLik");
	if (show_marginal) out += fmt(" %14s", "log p(y|M)");
	if (show_waic) out += fmt(" %10s %8s", "WAIC", "p_WAIC");
	if (show_loo) out += fmt(" %10s %8s", "LOO-IC", "p_LOO");
	out += "\n";
	for (auto &r : result.rows)
	{
		out += fmt("%-8d %6s", r.original_index + 1, format_npar(r.npar).c_str()) + number(r.loglik, 12, 1);
		if (show_marginal) out += number(r.log_marginal, 14, 2);
		if (show_waic) out += number(r.waic, 10, 1) + number(r.p_waic, 8, 1);
		if (show_loo) out += number(r.loo_ic, 10, 1) + number(r.p_loo, 8, 1);
		out += "\n";
	}

	// Differences, always model 1 against model 2 in the order of the
	// arguments (audit A6-F1).
	for (auto &p : result.pairs)
	{
		const int a = result.rows[p.index_a].original_index + 1, b = result.rows[p.index_b].original_index + 1;
		if (!std::isnan(p.log_bf))
		{
			out += fmt("\nLog Bayes factor (positive favors model %d):\n  %d vs %d:  log BF = %.2f", a, a, b, p.log_bf);
			if (p.log_bf != 0) out += fmt("  (favors model %d)", p.log_bf > 0 ? a : b);
			out += "\n";
		}
		if (!std::isnan(p.delta_waic) || !std::isnan(p.delta_loo))
		{
			out += fmt("\nInformation criteria, model %d minus model %d (negative favors model %d):\n", a, b, a);
			if (!std::isnan(p.delta_waic))
				out += fmt("  WAIC:    delta = %10.1f  SE = %10.1f\n", p.delta_waic, p.se_diff);
			if (!std::isnan(p.delta_loo))
				out += fmt("  LOO-IC:  delta = %10.1f  SE = %10.1f\n", p.delta_loo, p.se_loo_diff);
		}
	}

	// Reliability of the criteria.
	std::string diag;
	for (size_t i = 0; i < models.size(); i++)
		diag += str(format_loo_diagnostics(*models[i], String(fmt("Model %d: ", (int) i + 1))));
	if (!diag.empty()) out += "\n" + diag;
	out += "\n";
	return out;
}

static std::string format_frequentist_comparison(const std::vector<const Model *> &models)
{
	std::string out;
	const auto result = anova_compare(models);
	if (!result.same_data) throw error(result.data_message);

	for (auto &note : result.notes) out += "Note: " + str(note) + "\n";
	for (auto &w : result.warnings) out += "Warning: " + str(w) + "\n";

	// Models compared by their ML scores: the scores and compareML's degrees of freedom.
	const bool scores = std::any_of(result.rows.begin(), result.rows.end(), [](const AnovaRow &r) { return std::isfinite(r.ml_score); });
	out += fmt("\n%-8s %6s %12s %12s %12s %12s", "Model", "npar", "logLik", "AIC", "BIC", "deviance");
	if (scores) out += fmt(" %12s %6s", "ML score", "df");
	out += "\n";
	for (auto &r : result.rows)
	{
		out += fmt("%-8d %6s %12.4f %12.4f %12.4f %12.4f", r.original_index + 1, format_npar(r.npar).c_str(), r.loglik,
		           r.aic, r.bic, r.deviance);
		if (scores)
			out += std::isfinite(r.ml_score) ? fmt(" %12.4f %6s", r.ml_score, format_npar(r.ml_df).c_str()) : fmt(" %12s %6s", "--", "--");
		out += "\n";
	}

	if (result.has_tests())
	{
		out += fmt("\n%-12s %8s %12s %12s\n", "Comparison", "df", "Chi-sq", "Pr(>Chisq)");
		for (auto &p : result.pairs)
		{
			if (p.status != LrtStatus::Tested) continue;
			// Label in complex-vs-simpler order: a significant test favours
			// the model named first.
			const std::string label = fmt("%d vs %d", result.rows[p.index_b].original_index + 1,
			                              result.rows[p.index_a].original_index + 1);
			out += fmt("%-12s %8.0f %12.4f %12s\n", label.c_str(), p.df_diff, p.chisq, format_p(p.p_value).c_str());
		}
		out += "---\nNote: a significant test favors the more complex model (named first).\n";
	}
	out += "\n";
	return out;
}

String format_comparison_text(const Model &m1, const Model &m2)
{
	// Both models must use the same estimation method.
	if (m1.estimation != m2.estimation)
		throw error("Cannot compare a % model with a % model. Both models must use the same estimation method.",
		            estimation_name(m1.estimation), estimation_name(m2.estimation));

	const std::vector<const Model *> models = {&m1, &m2};
	return String(m1.is_bayesian() ? format_bayesian_comparison(models) : format_frequentist_comparison(models));
}

String format_comparison_text(const std::vector<const Model *> &models)
{
	if (models.size() < 2) throw error("At least two models are needed for a comparison.");
	for (auto *m : models)
	{
		if (m->estimation != models[0]->estimation)
			throw error("Cannot compare a % model with a % model. All models must use the same estimation method.",
			            estimation_name(models[0]->estimation), estimation_name(m->estimation));
	}
	return String(models[0]->is_bayesian() ? format_bayesian_comparison(models) : format_frequentist_comparison(models));
}

} // namespace phonometrica::stats
