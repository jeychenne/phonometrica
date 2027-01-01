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
 * Created: 17/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: simulation of the response of a fitted model, shared by the scaled residuals (scaled_residuals.cpp) and    *
 * the posterior predictive check (posterior_predictive.cpp): the inverse links and the samplers of the response       *
 * families, and the random effects that both redraw for every simulated data set.                                     *
 *                                                                                                                     *
 * Both draw new levels of every grouping factor (new speakers, new words), whether the term is written (1 + x | g),   *
 * s(g, bs=re) or s(x, g, bs=fs): the coefficients b_j of each level are drawn from N(0, L L'), L given by the         *
 * variance parameters of the model. The two functions differ in the parameters they use: the point estimates for the  *
 * scaled residuals, a draw of the posterior for the predictive check.                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SIMULATE_RESPONSE_HPP
#define PHONOMETRICA_SIMULATE_RESPONSE_HPP

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include <Eigen/Dense>
#include <phon/statistics/model.hpp>
#include <phon/statistics/sampling.hpp>

// Included only by files compiled with -ffp-contract=off (CMakeLists.txt; see sampling.hpp).

namespace phonometrica::stats {

enum class SimFamily { Gaussian, Binomial, Poisson, NegBin, Beta, Student };

// `what`: the name of the function, for the error message ("Residual diagnostics").
inline SimFamily sim_family(const String &family, const char *what)
{
	if (family == "gaussian") return SimFamily::Gaussian;
	if (family == "binomial") return SimFamily::Binomial;
	if (family == "poisson") return SimFamily::Poisson;
	if (family == "negbin") return SimFamily::NegBin;
	if (family == "beta") return SimFamily::Beta;
	if (family == "student") return SimFamily::Student;
	throw std::runtime_error(std::string(what) + " are not available for the family of this model.");
}

inline double sim_linkinv(double eta, SimFamily f)
{
	switch (f)
	{
	case SimFamily::Binomial:
	case SimFamily::Beta:
		return 1.0 / (1.0 + std::exp(-eta));
	case SimFamily::Poisson:
	case SimFamily::NegBin:
		return std::exp(std::clamp(eta, -30.0, 30.0));
	default:
		return eta;
	}
}

// One simulated response with mean mu. disp0, disp1: the dispersion in the parametrisation of the likelihood
// (family.hpp): the SD of a Gaussian response; theta of the negative binomial, variance mu + mu^2 / theta; phi of the
// beta, shapes mu phi and (1 - mu) phi; the scale sigma and the degrees of freedom nu of Student's t. The mean is
// clamped as in the likelihood. A beta response is not: when a shape is small, it is often far below 1e-10 or closer to
// 1 than that, and only the draws that a double rounds to 0 or 1 are moved, to the next number inside (0, 1).
inline double simulate_response(RandomStream &r, double mu, SimFamily f, double disp0, double disp1)
{
	switch (f)
	{
	case SimFamily::Gaussian:
		return mu + disp0 * r.normal();
	case SimFamily::Binomial:
		return r.bernoulli(std::clamp(mu, 1e-10, 1.0 - 1e-10));
	case SimFamily::Poisson:
		return r.poisson(std::max(mu, 1e-10));
	case SimFamily::NegBin:
		return r.negative_binomial(std::max(mu, 1e-10), disp0);
	case SimFamily::Beta:
	{
		mu = std::clamp(mu, 1e-10, 1.0 - 1e-10);
		return std::clamp(r.beta(mu * disp0, (1.0 - mu) * disp0), std::numeric_limits<double>::min(), 1.0 - 0x1p-53);
	}
	case SimFamily::Student:
		return mu + disp0 * r.student_t(disp1);
	}
	return mu;
}


// =====================================================================
// Random effects redrawn in the simulations
// =====================================================================

// One grouping factor of a (... | g) term, or one random-effect smooth: the design of its coefficients, which are
// drawn afresh for every simulation: b_j = L z_j, z_j ~ N(0, I), for every level j.
struct RedrawnDesign
{
	intptr_t nterms = 1;
	intptr_t nlevels = 0;
	std::vector<intptr_t> indices;      // per-observation level index [0, nlevels)
	std::vector<double> Z;              // n x nterms, row-major
};

// Lower triangular matrix from its packed lower triangle, row by row (RandomEffectGroup::cov_chol).
inline Eigen::MatrixXd unpack_lower_triangle(const double *packed, intptr_t q)
{
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
	intptr_t idx = 0;
	for (intptr_t r = 0; r < q; r++)
		for (intptr_t c = 0; c <= r; c++) L(r, c) = packed[idx++];
	return L;
}

// The design of a (... | g) term, stored with the model. Throws `refit` when it is missing.
inline RedrawnDesign redrawn_group_design(const RandomEffectGroup &re, intptr_t n, const char *refit)
{
	if ((intptr_t) re.indices.size() < n || (intptr_t) re.Z_design.size() < n * re.nterms || re.nterms < 1
	    || re.cov_chol.size() != re.nterms * (re.nterms + 1) / 2)
		throw std::runtime_error(refit);
	RedrawnDesign d;
	d.nterms = re.nterms;
	d.nlevels = re.nlevels;
	d.indices.assign(re.indices.begin(), re.indices.begin() + n);
	d.Z.assign(re.Z_design.begin(), re.Z_design.begin() + n * re.nterms);
	return d;
}

// The design of a random-effect smooth, from its columns in X.
//
// s(g, bs=re): the basis is an indicator (or a numeric by-variable) of the level, one non-zero column per row.
//
// A random smooth s(x, g, bs=fs): K coefficients per level of g (k_eff = K J); the row of an observation is the
// level's block (zero for the rows of other levels of a by-factor).
inline RedrawnDesign redrawn_smooth_design(const Model &m, const Model::SmoothResult &sm, const char *refit)
{
	const intptr_t n = m.nobs;
	if (m.X.ndim() != 2 || m.X.nrow() != n || m.X.ncol() < sm.col_start + sm.col_count || sm.col_count < 1)
		throw std::runtime_error(refit);
	const double *X = m.X.data();   // column-major n x p
	RedrawnDesign d;
	if (sm.is_factor_smooth())
	{
		const intptr_t K = sm.basis_data.k;
		if (K < 1 || sm.col_count % K != 0) throw std::runtime_error(refit);
		d.nterms = K;
	}
	const intptr_t K = d.nterms;
	d.nlevels = sm.col_count / K;
	d.indices.assign((size_t) n, 0);
	d.Z.assign((size_t) (n * K), 0.0);
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t j = 0; j < d.nlevels; j++)
		{
			bool nz = false;
			for (intptr_t c = 0; c < K && !nz; c++) nz = X[(sm.col_start + j * K + c) * n + i] != 0;
			if (!nz) continue;
			d.indices[(size_t) i] = j;
			for (intptr_t c = 0; c < K; c++) d.Z[(size_t) (i * K + c)] = X[(sm.col_start + j * K + c) * n + i];
			break;
		}
	}
	return d;
}

// The factor L of the coefficients of a random-effect smooth, from log10 of its smoothing parameters and the scale
// (sigma^2 for a Gaussian response, 1 for the other families, whose dispersion parameters are in the likelihood).
//
// s(g, bs=re): an identity penalty with smoothing parameter lambda (S_scale = 1), so that the coefficients have the
// prior N(0, scale/lambda) that the fitter's Bayesian covariance implies (Vp = scale (X'WX + S_lambda)^-1): the
// variance of the random effect, as mgcv's gam.vcomp gives it.
//
// s(x, g, bs=fs): the penalties are diagonal (build_fs_basis, build_fs_tp_basis): the wiggliness on the first K - M
// coefficients of a level, a ridge on each of the last M (M = 2 on the cubic basis, 1 on the thin plate basis with
// m = 1). Coefficient t of a level has the prior N(0, scale / (lambda_m d_m)), with lambda_m the smoothing parameter
// of its penalty and d_m the diagonal of that penalty once scaled: each of the variance components is redrawn from its
// own smoothing parameter, and the curve of each level is drawn afresh.
inline Eigen::MatrixXd redrawn_smooth_factor(const Model::SmoothResult &sm, const double *log10_lambda, double scale,
                                             const char *refit)
{
	if (!sm.is_factor_smooth())
		return Eigen::MatrixXd::Constant(1, 1, std::sqrt(std::max(scale / std::pow(10.0, log10_lambda[0]), 0.0)));
	const auto &bd = sm.basis_data;
	const intptr_t K = bd.k;
	const intptr_t npen = bd.fs_penalty_count(), M = npen - 1;
	if (K < M + 1 || M < 1 || (intptr_t) bd.penalty_diag.size() != npen || sm.n_penalties != npen)
		throw std::runtime_error(refit);
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(K, K);
	for (intptr_t c = 0; c < K; c++)
	{
		const intptr_t pm = (c < K - M) ? 0 : 1 + (c - (K - M));
		const double prec = std::pow(10.0, log10_lambda[pm]) * bd.penalty_diag[(size_t) pm];
		L(c, c) = prec > 0 ? std::sqrt(scale / prec) : 0.0;
	}
	return L;
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_SIMULATE_RESPONSE_HPP
