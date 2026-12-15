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
 * Created: 01/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Penalized regression spline basis construction for generalized additive models (GAMs).                     *
 *                                                                                                                     *
 * Currently implements the cubic regression spline ("cr") basis following Wood (2017) §5.3.1–5.3.2.                   *
 * The "cr" basis parameterizes a natural cubic spline in terms of its values at k knots.                              *
 * The penalty is the integrated squared second derivative (rank k−2, null space = linear functions).                  *
 *                                                                                                                     *
 * An identifiability constraint (sum-to-zero across the data) is absorbed by default, reducing the                    *
 * effective basis dimension from k to k−1. This ensures smooth terms are identifiable in the                          *
 * presence of an intercept.                                                                                           *
 *                                                                                                                     *
 * Mathematical references:                                                                                            *
 *   Green, P.J. & Silverman, B.W. (1994). Nonparametric Regression and Generalized Linear Models.                     *
 *   Wood, S.N. (2017). Generalized Additive Models: An Introduction with R (2nd ed.). CRC Press.                      *
 *   Eilers, P.H.C. & Marx, B.D. (1996). Flexible Smoothing with B-splines and Penalties.                              *
 *       Statistical Science, 11(2), 89–121.                                                                           *
 *                                                                                                                     *
 * mgcv: the bases of this file reimplement parts of the R package mgcv, version 1.9-3, by Simon N. Wood (Copyright    *
 * (C) Simon N. Wood; GNU General Public License version 2 or later, "GPL (>= 2)";                                     *
 * https://CRAN.R-project.org/package=mgcv), with Wood's publications, mgcv's documentation and its source code as the *
 * reference. Three parts are taken from mgcv's source, and are included here under the GNU GPL version 3 or later,    *
 * which mgcv's licence allows: the constructor of tensor products te() and ti() (build_tensor_basis, row_kronecker    *
 * and the tensor prediction of SmoothBasis::predict) is adapted from smooth.construct.tensor.smooth.spec,             *
 * tensor.prod.model.matrix, tensor.prod.penalties and Predict.matrix.tensor.smooth (Wood 2006); the constructor of    *
 * random smooths s(x, g, bs = "fs", xt = "cr") and s(x, g, bs = "fs", m = 1) (assemble_factor_smooth,                 *
 * build_fs_basis, build_fs_tp_basis, SmoothBasis::predict_factor_smooth) is adapted from                              *
 * smooth.construct.fs.smooth.spec, nat.param                                                                          *
 * (type 1, unit.fnorm) and Predict.matrix.fs.interaction; the penalty scaling (penalty_scale) is translated from the  *
 * scale.penalty block of smoothCon (R/smooth.r). The other parts reimplement the method: the one-dimensional thin     *
 * plate regression spline basis with m = 1 (build_fs_tp_basis, thin_plate_knots; smooth.construct.tp.smooth.spec and  *
 * Wood 2003: the shift of x by its mean, knots at its distinct values, the truncated eigen-decomposition and the      *
 * null space; mgcv's C routines construct_tprs and predict_tprs were not read; with more than 2,000 distinct values   *
 * the knots are chosen by a rule of Phonometrica's), the cubic regression spline basis                                *
 * (smooth.construct.cr.smooth.spec; Green & Silverman 1994;                                                           *
 * Wood 2017) with its default knots at quantiles of the unique covariate values (the same knots as place.knots) and   *
 * linear extrapolation beyond the outer knots (as mgcv's C routine crspl), the sum-to-zero constraint (smoothCon),    *
 * the uncentred basis of a numeric by-variable (smoothCon), random-effect smooths (smooth.construct.re.smooth.spec)   *
 * and the evaluation at new data (Predict.matrix), which follow mgcv's conventions. Validated against mgcv 1.9-3. See *
 * docs/about/acknowledgements.rst.                                                                                    *
 *                                                                                                                     *
 * References (in addition to those above):                                                                            *
 *   - Wood, S. N. (2003). Thin plate regression splines. Journal of the Royal Statistical Society, Series B 65(1),    *
 *     95-114.                                                                                                         *
 *   - Wood, S. N. (2006). Low-rank scale-invariant tensor product smooths for generalized additive mixed models.      *
 *     Biometrics 62(4), 1025-1036.                                                                                    *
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

#ifndef PHONOMETRICA_SMOOTH_HPP
#define PHONOMETRICA_SMOOTH_HPP

#include <limits>
#include <vector>
#include <phon/string.hpp>
#include <phon/array.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica::stats {

// A constructed spline basis with its penalty matrix.
//
// After construction, the basis matrix B (n × k_eff) is ready to be appended to a fixed-effects
// design matrix X. The penalty matrices S[m] (k_eff × k_eff each) are the wiggliness penalties
// to be used in the penalized objective: -ℓ(β) + Σ_m λ_m · β_s' S[m] β_s, each with its own
// smoothing parameter. The one-dimensional bases ("cr", "re") have a single penalty; tensor
// product smooths have one per margin, all acting on the same coefficients.
//
// The identifiability constraint (sum-to-zero over the fitting data) has already been absorbed,
// so k_eff = k − 1 for "cr" (one degree of freedom lost to the constraint).
//
// For prediction at new x-values, call predict(). This evaluates the unconstrained basis at the
// new points and applies the same constraint transformation, yielding an n_new × k_eff matrix.
struct SmoothBasis
{
	String type;           // basis type: "cr" (cubic regression spline)
	String variable;       // covariate name, e.g. "duration"
	intptr_t k;            // original basis dimension (number of knots)
	intptr_t k_eff;        // effective dimension after identifiability constraint (k − 1 for "cr")
	intptr_t penalty_rank; // rank of the penalty matrix (k − 2 for "cr")
	intptr_t null_dim;     // dimension of penalty null space (2 for "cr": intercept + slope)

	Array<double> B;       // n × k_eff basis matrix (identifiability constraint absorbed)
	std::vector<Array<double>> S; // k_eff × k_eff penalty matrices (absorbed, NOT yet rescaled)
	Array<double> knots;   // k knot positions

	// Penalty rescaling factors, one per penalty in S: mgcv's
	// scale.penalty = TRUE (smoothCon), which rescales each penalty S[m] by
	//   S_scale[m] = ‖B_raw‖∞² / ‖S_raw[m]‖₁
	// i.e. (max absolute row sum of the unconstrained basis over the fitting
	// data)² over the max absolute column sum of the unconstrained penalty.
	// The fitter multiplies S[m] by this factor so that λ is on mgcv's scale
	// and log10(λ) can be compared with log10(m$sp) directly. By-factor
	// smooths share the factors of the full-data basis, as in mgcv. 1 for
	// "re" bases: mgcv computes the factor for them too, on the basis before
	// the by-variable is applied, where it equals 1 (indicator columns,
	// identity penalty).
	std::vector<double> S_scale;

	// Internal: k × k matrix F mapping knot values to second derivatives at knots.
	// F[0,:] = F[k-1,:] = 0 (natural boundary conditions).
	// Needed for evaluation at new points.
	Array<double> F_deriv2;

	// Internal: k × (k−1) constraint absorption matrix Z.
	// B_absorbed = B_raw * Z, S_absorbed = Z' * S_raw * Z.
	// Needed for prediction at new points.
	Array<double> Z_absorb;

	// Levels seen at fit time. Populated only for type == "re": carries the
	// sorted unique levels of the grouping factor (in the
	// same order used to build the indicator columns of B). Needed at
	// predict time to map new-data category strings back to the column
	// indices that correspond to known levels — and to detect unseen levels
	// so the predict path can refuse them when allow_new_levels is false.
	// Empty for non-"re" bases.
	Array<String> levels;

	// Margins of a tensor product smooth (type "te" or "ti"), in formula
	// order: each is a "cr" basis carrying only what evaluation needs
	// (variable, k, knots, F_deriv2, and for ti() its own constraint
	// Z_absorb, k_i × (k_i − 1)). For te(), the tensor basis has k = Π k_i
	// columns before the constraint, and Z_absorb (k × k_eff) applies the
	// sum-to-zero constraint to the margins' row-wise Kronecker product. For
	// ti(), the margins are centred instead and the product is not
	// constrained (Z_absorb empty, k_eff = Π (k_i − 1)). Empty for
	// one-dimensional bases.
	std::vector<SmoothBasis> margins;

	// Mean of the covariate over the rows used in the fit ("cr" bases, and
	// each margin of a tensor product): the value at which marginal means,
	// contrasts and trends evaluate the smooth (audit A7-F7), as emmeans does
	// on a gam. NaN when unknown (other bases, or a model saved before it
	// was recorded).
	double mean = std::numeric_limits<double>::quiet_NaN();

	// A smooth with a numeric by-variable z (s(x, by=z), mgcv's varying-
	// coefficient term; with z coded 0/1, a "binary difference smooth"): the
	// mean of z over the rows used in the fit, the value at which marginal
	// means and effect plots evaluate the term z·f(x). NaN otherwise.
	double by_mean = std::numeric_limits<double>::quiet_NaN();

	bool is_tensor() const { return type == "te" || type == "ti"; }

	// Random smooth s(x, g, bs=fs) (type "fs"): k is the dimension of the
	// curve of one level (K), k_eff = K × J for the J levels in `levels`.
	// On the cubic regression spline (fs_base "cr", or empty in models saved
	// before the thin plate version existed), knots and F_deriv2 are those
	// of the uncentred cr basis of x, and Z_absorb holds the K × K
	// reparameterisation P (a level's block of columns is the raw cr basis
	// times P; see build_fs_basis); its three penalties are the wiggliness
	// and the two ridges on the null space (straight lines). On the thin
	// plate regression spline with m = 1 (fs_base "tp", p_order 1; see
	// build_fs_tp_basis), knots holds the knots of the basis on the scale of
	// x (the distinct values of x, or 2,000 of them), shift the mean of x
	// over the fit, and Z_absorb the (n_knots + 1) × K matrix W that maps a
	// row [η(|x − u_1|), ..., η(|x − u_n|), 1] (x and the knots u_j shifted)
	// to the level's K columns; its two penalties are the wiggliness and a
	// ridge on the constant (a random intercept).
	bool is_factor_smooth() const { return type == "fs"; }

	// The basis of the curves of a random smooth: "cr" or "tp" (see above).
	String fs_base;
	// Thin plate random smooth: the order m of the penalty (1), and the
	// mean of x over the rows of the fit, subtracted from x and the knots.
	intptr_t p_order = 0;
	double shift = 0.0;

	bool is_thin_plate() const { return type == "fs" && fs_base == "tp"; }

	// Number of smoothing parameters of a random smooth: the wiggliness, and
	// one ridge per direction of the null space (2 for "cr", 1 for "tp" with
	// m = 1).
	intptr_t fs_penalty_count() const { return is_thin_plate() ? 1 + p_order : 3; }

	// The version of a random smooth, as SmoothTerm::fs_version(): "tp1" (thin
	// plate, m = 1) or "cr" (cubic).
	String fs_version() const { return is_thin_plate() ? String("tp1") : String("cr"); }

	// Random smooth: the value on the diagonal of each of its three penalties
	// once scaled by S_scale (the same for every level and coefficient that the
	// penalty touches): the prior precision of the coefficients per unit of
	// smoothing parameter, scale·(λ_m · penalty_diag[m])⁻¹ being their
	// variance. Saved with the model (scaled residuals redraw the term).
	std::vector<double> penalty_diag;

	// Evaluate a random smooth at new data: x and the index of the row's level
	// in `levels` (−1 for a level not seen in the fit, which gets zeros).
	// Returns an n_new × k_eff matrix.
	Array<double> predict_factor_smooth(const std::vector<double> &x_new, const std::vector<intptr_t> &level_new) const;

	// Evaluate the constrained basis at new x-values (for prediction and plotting).
	// Returns an n_new × k_eff matrix. One-dimensional bases only.
	Array<double> predict(const std::vector<double> &x_new) const;

	// Evaluate the constrained basis at new points given one vector of
	// values per covariate (one for "cr", one per margin for "te", all of the
	// same length n_new). Returns an n_new × k_eff matrix.
	Array<double> predict(const std::vector<std::vector<double>> &x_new) const;
};


// Construct a cubic regression spline ("cr") basis.
//
// Given n data values in x, places k knots at quantiles of the unique values and constructs:
//   - The basis matrix B (n × k_eff)
//   - The penalty matrix S (k_eff × k_eff)
//   - All internal data needed for predict() at new x-values.
//
// Throws if k < 3, or if there are fewer unique values than k.
//
// \param x       covariate values (n observations, 0-indexed std::vector)
// \param k       basis dimension = number of knots (default 10, minimum 3)
// \return a fully constructed SmoothBasis
// With centred = false the sum-to-zero constraint is not absorbed (k_eff = k,
// Z_absorb = I, null space of dimension 2): the basis of mgcv's s(x, by = z)
// for a numeric z that is not constant, which smoothCon builds without a
// constraint since the term z·f(x) is not confounded with the intercept. The
// penalty scale is computed on the same raw basis in both cases.
SmoothBasis build_cr_basis(const std::vector<double> &x, intptr_t k = 10, bool centred = true);


// Construct a tensor product smooth ("te") of cubic regression spline
// margins, as mgcv's te(x1, ..., xd, bs = "cr", k = c(k1, ..., kd))
// (smooth.construct.tensor.smooth.spec, then smoothCon; Wood 2006,
// Biometrics 62(4), and Wood 2017 §5.6.2).
//
// Each margin i is an unconstrained "cr" basis B_i (n × k_i) with penalty
// S_i, knots at quantiles of x_i. ("cr" margins keep their own
// parameterisation: mgcv marks them noterp, so te()'s np reparameterisation
// does not apply.) The tensor basis is the row-wise Kronecker product
//   X[r, :] = B_1[r, :] ⊗ ... ⊗ B_d[r, :]   (k = Π k_i columns),
// with the last margin's index varying fastest, and there is one penalty
// per margin,
//   S̃_i = I_{k_1} ⊗ ... ⊗ S_i ⊗ ... ⊗ I_{k_d},
// each with its own smoothing parameter: wiggliness along x_i, measured
// at every value of the other covariates. The sum-to-zero constraint is
// absorbed into X and every S̃_i as for "cr", and each penalty gets its own
// mgcv scale.penalty factor (S_scale[i]).
//
// \param x  one vector of covariate values per margin (all of length n)
// \param k  basis dimension per margin (each ≥ 3)
SmoothBasis build_te_basis(const std::vector<std::vector<double>> &x, const std::vector<intptr_t> &k);


// Construct a tensor product interaction ("ti"), as mgcv's
// ti(x1, ..., xd, bs = "cr", k = c(k1, ..., kd)): as te(), except that
// each margin is centred (sum-to-zero over the data, absorbed) before the
// product and the product itself is not constrained. The term then
// excludes the main effects of its variables (and, for three or more, the
// lower-order interactions), so s(x) + s(z) + ti(x, z) decomposes a
// surface into main effects and interaction, each with its own smoothing
// parameters. k_eff = Π (k_i − 1).
SmoothBasis build_ti_basis(const std::vector<std::vector<double>> &x, const std::vector<intptr_t> &k);


// Construct a P-spline basis (Eilers & Marx 1996).
//
// Uses a B-spline basis of order m (default 3 = cubic) with a d-th order difference penalty
// (default d=2) on the coefficients. k equally-spaced knots span the range of x.
//
// \param x       covariate values
// \param k       number of basis functions (default 10, minimum m+1)
// \param m       spline order: 1=linear, 2=quadratic, 3=cubic (default 3)
// \param d       difference penalty order (default 2)
// \return a fully constructed SmoothBasis
// SmoothBasis build_ps_basis(const std::vector<double> &x, intptr_t k = 10, int m = 3, int d = 2);
// TODO: implement after cr is validated.


// Construct a random smooth s(x, g, bs = "fs", xt = "cr", k = K), mgcv's
// factor-smooth interaction on the cubic regression spline basis
// (smooth.construct.fs.smooth.spec with nat.param): a curve of x for each
// level of g, without identifiability constraint, in a parameterisation
// where its three penalties are diagonal: the wiggliness (rank K − 2 per
// level) and a ridge on each of the two directions of the penalty's null
// space (the straight lines), i.e. random curves with a random intercept and
// slope, one variance each, shared by the levels. See smooth.cpp for the
// construction and for the rotation of the null space, which follows what
// mgcv's eigen() gives.
//
// \param x            covariate values (all the rows of the fit)
// \param levels       sorted unique levels of g
// \param level_index  per-observation index into levels (0-based)
// \param k            dimension of each level's curve (≥ 3)
SmoothBasis build_fs_basis(const std::vector<double> &x, const Array<String> &levels,
                           const std::vector<intptr_t> &level_index, intptr_t k = 10);


// The largest number of knots of a thin plate regression spline basis, as
// mgcv's default max.knots.
constexpr intptr_t thin_plate_max_knots = 2000;

// The knots of a one-dimensional thin plate regression spline basis on x:
// the distinct values of x in increasing order, as mgcv takes them; with
// more than max_knots distinct values, max_knots of them chosen by a
// deterministic rule of Phonometrica's (mgcv draws a random subset): the
// values of ranks round(i (n_u − 1) / (max_knots − 1)), i = 0 ... max_knots − 1,
// among the n_u distinct values in increasing order, which keeps the
// smallest and the largest. Export to R passes these knots to mgcv
// (knots = list(x = ...)), which then builds the same basis.
std::vector<double> thin_plate_knots(const std::vector<double> &x, intptr_t max_knots = thin_plate_max_knots);

// Construct a random smooth s(x, g, bs = "fs", m = 1, k = K), mgcv's
// factor-smooth interaction on its default basis, the thin plate regression
// spline (Wood 2003), with a penalty on the first derivative (m = 1): a
// curve of x for each level of g, without identifiability constraint, in a
// parameterisation where its two penalties are diagonal: the wiggliness
// (rank K − 1 per level) and a ridge on the constant, the penalty's null
// space, i.e. random curves that include a true random intercept. Slopes
// are part of the penalized wiggliness. Only m = 1 is available (mgcv's
// default m = 2 has a two-dimensional null space, whose parameterisation
// depends on details of mgcv's compiled code). See smooth.cpp.
//
// \param x            covariate values (all the rows of the fit)
// \param levels       sorted unique levels of g
// \param level_index  per-observation index into levels (0-based)
// \param k            dimension of each level's curve (≥ 2; mgcv's default 9)
// \param knots        the knots on the scale of x (thin_plate_knots(x) if empty)
SmoothBasis build_fs_tp_basis(const std::vector<double> &x, const Array<String> &levels,
                              const std::vector<intptr_t> &level_index, intptr_t k = 9,
                              const std::vector<double> &knots = {});


// Construct a random-effect ("re") basis for a categorical grouping factor.
//
// This implements the equivalent of mgcv's bs="re": a penalized indicator matrix
// with identity penalty, suitable for modelling random intercepts (and random slopes)
// within the penalized regression (GAM) framework.
//
// Random intercepts (slope_values empty):
//   B = n × J indicator matrix (B[i,j] = 1 if observation i belongs to level j)
//
// Random slopes (slope_values provided):
//   B[i,j] = slope_values[i] if observation i belongs to level j, else 0.
//   This is equivalent to mgcv's s(group, by=x, bs="re").
//
// In both cases:  S = I  (J × J identity penalty)
//
// The smoothing parameter λ selected by GCV maps to a variance component:
//   σ²_u = σ²_ε / λ
//
// No identifiability constraint is applied: the penalty shrinks random effects
// toward zero, and the fixed effects capture the population-level structure.
//
// \param levels        sorted unique levels (Array of Strings)
// \param indices       per-observation level index (0-based, length n)
// \param nobs          number of observations
// \param slope_values  numeric covariate values for random slopes (empty for intercepts)
// \return a SmoothBasis with type="re", k_eff=J, penalty_rank=J, null_dim=0.
SmoothBasis build_re_basis(const Array<String> &levels,
                           const std::vector<intptr_t> &indices,
                           intptr_t nobs,
                           const std::vector<double> &slope_values = {});

} // namespace phonometrica::stats

#endif // PHONOMETRICA_SMOOTH_HPP
