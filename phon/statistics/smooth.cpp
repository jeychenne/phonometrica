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
 * Purpose: see header.                                                                                                *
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
 * docs/about/adapted-code.rst.                                                                                        *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   - Wood, S. N. (2003). Thin plate regression splines. Journal of the Royal Statistical Society, Series B 65(1),    *
 *     95-114.                                                                                                         *
 *   - Golub, G. H. & Van Loan, C. F. (2013). Matrix Computations (4th ed.). Johns Hopkins University Press.           *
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

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <set>
#include <phon/statistics/smooth.hpp>

namespace phonometrica::stats {

namespace {

// =====================================================================
// Knot placement
// =====================================================================

// Place k knots at quantiles of the unique data values.
// This follows mgcv's default strategy: if there are n_unique unique values and we need k knots,
// place them at evenly-spaced quantiles of the sorted unique values.
static std::vector<double> place_knots_at_quantiles(const std::vector<double> &x, intptr_t k)
{
	// Collect sorted unique values.
	std::set<double> unique_set(x.begin(), x.end());
	std::vector<double> unique_sorted(unique_set.begin(), unique_set.end());
	intptr_t n_unique = (intptr_t)unique_sorted.size();

	if (n_unique < k)
	{
		throw error("Smooth term requires at least % unique covariate values for k=% knots (found %)",
		            k, k, n_unique);
	}

	std::vector<double> knots(k);

	if (n_unique == k)
	{
		// Exactly enough unique values: use them directly.
		for (intptr_t i = 0; i < k; i++) {
			knots[i] = unique_sorted[i];
		}
	}
	else
	{
		// Place at quantiles: knot j is at quantile j/(k-1) of the unique values.
		for (intptr_t j = 0; j < k; j++)
		{
			double frac = (double)j / (double)(k - 1);
			double pos = frac * (double)(n_unique - 1);
			intptr_t lo = (intptr_t)std::floor(pos);
			intptr_t hi = (intptr_t)std::ceil(pos);
			double p = pos - lo;
			knots[j] = (1.0 - p) * unique_sorted[lo] + p * unique_sorted[hi];
		}
	}

	return knots;
}


// =====================================================================
// Penalty matrix construction (Green & Silverman 1994, §2.3)
// =====================================================================
//
// For k knots t[0] < t[1] < ... < t[k-1] with intervals h[i] = t[i+1] - t[i]:
//
// Q is k × (k-2): maps knot values f to the RHS of the tridiagonal system for second derivatives.
//     Q[j, j]   = 1/h[j]
//     Q[j+1, j] = -1/h[j] - 1/h[j+1]
//     Q[j+2, j] = 1/h[j+1]
//   for j = 0, ..., k-3 (column index)
//
// R is (k-2) × (k-2) symmetric tridiagonal:
//     R[j, j]   = (h[j] + h[j+1]) / 3
//     R[j, j+1] = R[j+1, j] = h[j+1] / 6
//   for j = 0, ..., k-3
//
// Penalty: S = Q * R^{-1} * Q'   (k × k, rank k-2)
//
// The second-derivative-to-knot-value mapping: F = [0; R^{-1} * Q'; 0]  (k × k)
//   F[0, :] = F[k-1, :] = 0 (natural boundary conditions)

struct CrMatrices
{
	Matrix<double> Q;       // k × (k-2)
	Matrix<double> R;       // (k-2) × (k-2) tridiagonal
	Matrix<double> S;       // k × k penalty
	Matrix<double> F;       // k × k second-derivative mapping
};


static CrMatrices build_cr_matrices(const std::vector<double> &knots)
{
	using namespace Eigen;

	intptr_t k = (intptr_t)knots.size();
	intptr_t km2 = k - 2;

	// Interval widths.
	std::vector<double> h(k - 1);
	for (intptr_t i = 0; i < k - 1; i++) {
		h[i] = knots[i + 1] - knots[i];
	}

	CrMatrices cm;

	// Build Q (k × (k-2)).
	cm.Q = Matrix<double>::Zero(k, km2);
	for (intptr_t j = 0; j < km2; j++)
	{
		cm.Q(j,     j) = 1.0 / h[j];
		cm.Q(j + 1, j) = -1.0 / h[j] - 1.0 / h[j + 1];
		cm.Q(j + 2, j) = 1.0 / h[j + 1];
	}

	// Build R ((k-2) × (k-2)) symmetric tridiagonal.
	cm.R = Matrix<double>::Zero(km2, km2);
	for (intptr_t j = 0; j < km2; j++)
	{
		cm.R(j, j) = (h[j] + h[j + 1]) / 3.0;
		if (j + 1 < km2)
		{
			cm.R(j, j + 1) = h[j + 1] / 6.0;
			cm.R(j + 1, j) = h[j + 1] / 6.0;
		}
	}

	// Solve R^{-1} * Q' via Cholesky (R is SPD).
	// Result: F_inner = R^{-1} * Q'  ((k-2) × k)
	LLT<Matrix<double>> llt(cm.R);
	if (llt.info() != Eigen::Success) {
		throw error("Penalty matrix R is not positive definite (degenerate knot spacing?)");
	}
	Matrix<double> F_inner = llt.solve(cm.Q.transpose()); // (k-2) × k

	// Penalty: S = Q * F_inner = Q * R^{-1} * Q'  (k × k)
	cm.S = cm.Q * F_inner;

	// Full second-derivative mapping: F (k × k)
	// F[0, :] = 0, F[k-1, :] = 0 (natural BC), F[1..k-2, :] = F_inner
	cm.F = Matrix<double>::Zero(k, k);
	cm.F.block(1, 0, km2, k) = F_inner;

	return cm;
}


// =====================================================================
// Basis evaluation at arbitrary points
// =====================================================================
//
// For a natural cubic spline with knot values f and second derivatives δ = F * f,
// evaluation at point x in [t[l], t[l+1]] with p = (x - t[l]) / h[l]:
//
//   s(x) = (1−p) f[l] + p f[l+1]
//          + h[l]² [ (1−p)³ − (1−p) ] δ[l] / 6
//          + h[l]² [ p³ − p ] δ[l+1] / 6
//
// The basis matrix B (n × k) has B[i, j] = value of j-th basis function at x_i.
// The j-th basis function is the natural cubic spline with f = e_j (unit vector).
//
// Efficient computation: instead of solving k tridiagonal systems, we use
// the precomputed F matrix. For each evaluation point x_i in [t[l], t[l+1]]:
//
//   B[i, :] = (1−p) e_l' + p e_{l+1}'
//             + (h² ((1−p)³ − (1−p)) / 6) · F[l, :]
//             + (h² (p³ − p) / 6) · F[l+1, :]
//
// Cost: O(n × k) after F is precomputed.

static Matrix<double> evaluate_cr_basis(const std::vector<double> &x,
                                         const std::vector<double> &knots,
                                         const Matrix<double> &F)
{
	intptr_t n = (intptr_t)x.size();
	intptr_t k = (intptr_t)knots.size();
	Matrix<double> B = Matrix<double>::Zero(n, k);

	// Precompute interval widths.
	std::vector<double> h(k - 1);
	for (intptr_t i = 0; i < k - 1; i++) {
		h[i] = knots[i + 1] - knots[i];
	}

	for (intptr_t i = 0; i < n; i++)
	{
		double xi = x[i];

		// Outside the boundary knots a natural cubic spline is linear, so
		// extrapolate along the tangent at the boundary knot (as mgcv's crspl
		// does). With p = 0 or 1 in the derivative of the interval formula
		// below:
		//   s'(t[0])   = (f[1] − f[0]) / h[0]       − h[0]   (2δ[0] + δ[1])     / 6
		//   s'(t[k−1]) = (f[k−1] − f[k−2]) / h[k−2] + h[k−2] (δ[k−2] + 2δ[k−1]) / 6
		// (δ[0] = δ[k−1] = 0 for a natural spline; kept for clarity.)
		if (xi < knots[0])
		{
			double hl = h[0];
			double dx = xi - knots[0];  // < 0
			B(i, 0) += 1.0 - dx / hl;
			B(i, 1) += dx / hl;
			for (intptr_t j = 0; j < k; j++) {
				B(i, j) -= dx * hl * (2.0 * F(0, j) + F(1, j)) / 6.0;
			}
			continue;
		}
		if (xi > knots[k - 1])
		{
			double hl = h[k - 2];
			double dx = xi - knots[k - 1];  // > 0
			B(i, k - 1) += 1.0 + dx / hl;
			B(i, k - 2) -= dx / hl;
			for (intptr_t j = 0; j < k; j++) {
				B(i, j) += dx * hl * (F(k - 2, j) + 2.0 * F(k - 1, j)) / 6.0;
			}
			continue;
		}

		// Find the interval: t[l] <= xi <= t[l+1].
		intptr_t l;
		if (xi == knots[k - 1])
		{
			l = k - 2;
		}
		else
		{
			// Binary search.
			auto it = std::upper_bound(knots.begin(), knots.end(), xi);
			l = (intptr_t)(it - knots.begin()) - 1;
			if (l < 0) l = 0;
			if (l > k - 2) l = k - 2;
		}

		double p = (xi - knots[l]) / h[l];  // 0 ≤ p ≤ 1
		double h2 = h[l] * h[l];
		double w1 = 1.0 - p;

		// Cubic correction weights.
		double c_l   = h2 * (w1 * w1 * w1 - w1) / 6.0;   // weight for δ[l]
		double c_l1  = h2 * (p * p * p - p) / 6.0;         // weight for δ[l+1]

		// Linear interpolation contribution.
		B(i, l)     += w1;
		B(i, l + 1) += p;

		// Cubic correction via the second-derivative mapping F.
		for (intptr_t j = 0; j < k; j++)
		{
			B(i, j) += c_l * F(l, j) + c_l1 * F(l + 1, j);
		}
	}

	return B;
}


// =====================================================================
// Identifiability constraint absorption
// =====================================================================
//
// A smooth term must be centered when used alongside an intercept.
// The constraint is: Σ_i B[i, j] = 0 for each j, i.e. each column of B sums to zero.
// Equivalently: 1'B = 0.
//
// We absorb this via QR decomposition:
//   c = B' 1     (k × 1 vector of column sums)
//   QR(c) = Q_c R_c    where Q_c is k × k orthogonal
//   Z = Q_c[:, 1:]     (k × (k-1), spans null space of c')
//   B_constrained = B Z    (n × (k-1))
//   S_constrained = Z' S Z ((k-1) × (k-1))

struct ConstraintResult
{
	Matrix<double> B;    // n × (k-1)
	Matrix<double> S;    // (k-1) × (k-1)
	Matrix<double> Z;    // k × (k-1) absorption matrix
};


static ConstraintResult absorb_constraint(const Matrix<double> &B_raw,
                                           const Matrix<double> &S_raw)
{
	using namespace Eigen;

	intptr_t n = B_raw.rows();
	intptr_t k = B_raw.cols();

	// Column sums vector.
	ColVector<double> c = B_raw.colwise().sum().transpose();  // k × 1

	// QR decomposition of c.
	HouseholderQR<ColVector<double>> qr(c);
	Matrix<double> Q_full = qr.householderQ();  // k × k orthogonal

	// Z = columns 1..k-1 of Q_full (skipping column 0 which spans c).
	Matrix<double> Z = Q_full.rightCols(k - 1);  // k × (k-1)

	ConstraintResult cr;
	cr.B = B_raw * Z;      // n × (k-1)
	cr.S = Z.transpose() * S_raw * Z;  // (k-1) × (k-1)
	cr.Z = Z;

	return cr;
}


// Row-wise Kronecker product of the margins' bases (each n × k_i): row r of
// the result is B_1[r, :] ⊗ ... ⊗ B_d[r, :], the last margin's index varying
// fastest (mgcv's tensor.prod.model.matrix). Adapted from mgcv 1.9-3
// (Copyright (C) Simon N. Wood; GNU GPL version 2 or later; see the header).
static Matrix<double> row_kronecker(const std::vector<Matrix<double>> &B)
{
	intptr_t n = B.front().rows();
	Matrix<double> T = B.front();
	for (size_t m = 1; m < B.size(); m++)
	{
		intptr_t ka = T.cols(), kb = B[m].cols();
		Matrix<double> U(n, ka * kb);
		for (intptr_t a = 0; a < ka; a++) {
			for (intptr_t b = 0; b < kb; b++) {
				U.col(a * kb + b) = T.col(a).cwiseProduct(B[m].col(b));
			}
		}
		T = std::move(U);
	}
	return T;
}


// Absorption matrix Z (k × (k−1)) of the sum-to-zero constraint 1'B Z = 0,
// computed as in absorb_constraint.
static Matrix<double> constraint_null_space(const Matrix<double> &B_raw)
{
	intptr_t k = B_raw.cols();
	ColVector<double> c = B_raw.colwise().sum().transpose();
	Eigen::HouseholderQR<ColVector<double>> qr(c);
	Matrix<double> Q_full = qr.householderQ();
	return Q_full.rightCols(k - 1);
}


// mgcv's scale.penalty factor ‖B_raw‖∞² / ‖S‖₁ (see build_cr_basis), 1 if
// either norm is zero. Translated from the scale.penalty block of smoothCon
// (R/smooth.r) of mgcv 1.9-3 (Copyright (C) Simon N. Wood; GNU GPL version 2
// or later; see the header): the same norms and ratio, applied at the same
// stage (the raw full-data basis, before the constraint and the by-variable).
static double penalty_scale(const Matrix<double> &B_raw, const Matrix<double> &S)
{
	double max_row_sum = B_raw.rows() > 0 ? B_raw.cwiseAbs().rowwise().sum().maxCoeff() : 0.0;
	double max_col_sum = S.cols() > 0 ? S.cwiseAbs().colwise().sum().maxCoeff() : 0.0;
	return (max_col_sum > 0.0 && max_row_sum > 0.0) ? max_row_sum * max_row_sum / max_col_sum : 1.0;
}


static Array<double> to_array(const Matrix<double> &M)
{
	Array<double> A(M.rows(), M.cols(), 0.0);
	for (intptr_t j = 0; j < M.cols(); j++) {
		for (intptr_t i = 0; i < M.rows(); i++) {
			A(i, j) = M(i, j);
		}
	}
	return A;
}


static double vector_mean_local(const std::vector<double> &x)
{
	double s = 0.0;
	for (double v : x) s += v;
	return x.empty() ? std::numeric_limits<double>::quiet_NaN() : s / double(x.size());
}

// Unconstrained "cr" basis of one margin evaluated at x (n × k).
static Matrix<double> evaluate_margin(const SmoothBasis &mg, const std::vector<double> &x)
{
	std::vector<double> knots_vec((size_t) mg.k);
	for (intptr_t i = 0; i < mg.k; i++) knots_vec[(size_t) i] = mg.knots[i];
	Eigen::Map<const Matrix<double>> F(mg.F_deriv2.data(), mg.k, mg.k);
	return evaluate_cr_basis(x, knots_vec, F);
}

} // anonymous namespace


// =====================================================================
// Public: build_cr_basis
// =====================================================================

SmoothBasis build_cr_basis(const std::vector<double> &x, intptr_t k, bool centred)
{
	using namespace Eigen;

	if (k < 3) {
		throw error("Cubic regression spline requires k >= 3 (got %)", k);
	}
	if (x.empty()) {
		throw error("Cannot build smooth basis from empty data");
	}

	intptr_t n = (intptr_t)x.size();

	// ── Place knots at quantiles ─────────────────────────────────────

	auto knots_vec = place_knots_at_quantiles(x, k);

	// ── Build penalty matrix and second-derivative mapping ───────────

	auto cm = build_cr_matrices(knots_vec);

	// ── Evaluate raw basis at data points ────────────────────────────

	Matrix<double> B_raw = evaluate_cr_basis(x, knots_vec, cm.F);

	// ── Absorb identifiability constraint ────────────────────────────

	ConstraintResult absorbed;
	if (centred) absorbed = absorb_constraint(B_raw, cm.S);
	else
	{
		absorbed.B = B_raw;
		absorbed.S = cm.S;
		absorbed.Z = Matrix<double>::Identity(k, k);
	}

	// ── Penalty scale (mgcv scale.penalty) ───────────────────────────
	//
	// mgcv computes this in smoothCon() on the raw basis, before the
	// constraint is absorbed and before a by-factor splits the basis into
	// per-level copies, so every level shares it:
	//   maXX = norm(X, "I")^2;  maS = norm(S) / maXX;  S <- S / maS
	// The fitter applies it (fitting.cpp); it does not change the fit,
	// only the scale on which λ is reported and searched.

	double max_row_sum = 0.0;
	for (intptr_t i = 0; i < n; i++) {
		max_row_sum = std::max(max_row_sum, B_raw.row(i).cwiseAbs().sum());
	}
	double max_col_sum = 0.0;
	for (intptr_t j = 0; j < k; j++) {
		max_col_sum = std::max(max_col_sum, cm.S.col(j).cwiseAbs().sum());
	}

	// ── Pack into SmoothBasis ────────────────────────────────────────

	SmoothBasis sb;
	sb.type = "cr";
	sb.S_scale.push_back((max_col_sum > 0.0 && max_row_sum > 0.0) ? max_row_sum * max_row_sum / max_col_sum : 1.0);
	sb.k = k;
	sb.k_eff = centred ? k - 1 : k;
	sb.penalty_rank = k - 2;
	sb.null_dim = 2;  // penalty null space: constant + linear (before the constraint)

	// Copy knots to Array.
	sb.knots = Array<double>(k, 0.0);
	for (intptr_t i = 0; i < k; i++) {
		sb.knots[i] = knots_vec[i];
	}

	// Copy B (n × k_eff) into 2D Array.
	sb.B = Array<double>(n, sb.k_eff, 0.0);
	for (intptr_t j = 0; j < sb.k_eff; j++) {
		for (intptr_t i = 0; i < n; i++) {
			sb.B(i, j) = absorbed.B(i, j);
		}
	}

	// Copy S (k_eff × k_eff) into 2D Array: the single penalty of a "cr" basis.
	Array<double> S(sb.k_eff, sb.k_eff, 0.0);
	for (intptr_t j = 0; j < sb.k_eff; j++) {
		for (intptr_t i = 0; i < sb.k_eff; i++) {
			S(i, j) = absorbed.S(i, j);
		}
	}
	sb.S.push_back(std::move(S));

	// Store F_deriv2 (k × k) for prediction.
	sb.F_deriv2 = Array<double>(k, k, 0.0);
	for (intptr_t j = 0; j < k; j++) {
		for (intptr_t i = 0; i < k; i++) {
			sb.F_deriv2(i, j) = cm.F(i, j);
		}
	}

	// Store Z_absorb (k × (k-1)) for prediction.
	sb.Z_absorb = Array<double>(k, sb.k_eff, 0.0);
	for (intptr_t j = 0; j < sb.k_eff; j++) {
		for (intptr_t i = 0; i < k; i++) {
			sb.Z_absorb(i, j) = absorbed.Z(i, j);
		}
	}

	return sb;
}


// =====================================================================
// Public: SmoothBasis::predict
// =====================================================================

Array<double> SmoothBasis::predict(const std::vector<double> &x_new) const
{
	using namespace Eigen;

	// Random-effect basis: prediction at new data returns zeros
	// (new levels get the population mean, i.e. random effect = 0).
	if (type == "re")
	{
		intptr_t n_new = (intptr_t)x_new.size();
		return Array<double>(n_new, k_eff, 0.0);
	}

	if (is_tensor()) {
		throw error("Tensor product smooth takes % covariates (got 1)", (intptr_t) margins.size());
	}
	if (type == "fs") {
		throw error("Internal error: a random smooth is evaluated with predict_factor_smooth");
	}

	intptr_t n_new = (intptr_t)x_new.size();

	// Recover knots as std::vector.
	std::vector<double> knots_vec(k);
	for (intptr_t i = 0; i < k; i++) {
		knots_vec[i] = knots[i];
	}

	// Recover F as Eigen matrix.
	Map<Matrix<double>> F_map(const_cast<double *>(F_deriv2.data()), k, k);

	// Evaluate raw basis at new points (n_new × k).
	Matrix<double> B_raw = evaluate_cr_basis(x_new, knots_vec, F_map);

	// Apply the same constraint absorption: B_new = B_raw * Z.
	Map<Matrix<double>> Z_map(const_cast<double *>(Z_absorb.data()), k, k_eff);
	Matrix<double> B_new = B_raw * Z_map;

	// Pack into 2D Array.
	Array<double> result(n_new, k_eff, 0.0);
	for (intptr_t j = 0; j < k_eff; j++) {
		for (intptr_t i = 0; i < n_new; i++) {
			result(i, j) = B_new(i, j);
		}
	}

	return result;
}


// =====================================================================
// Public: build_te_basis
// =====================================================================

// te() and ti() differ only in where the sum-to-zero constraint goes: on
// the tensor product (te), or on each margin before the product (ti).
// Adapted from smooth.construct.tensor.smooth.spec, tensor.prod.model.matrix
// and tensor.prod.penalties of mgcv 1.9-3 (Copyright (C) Simon N. Wood; GNU
// GPL version 2 or later; see the header): the same order of steps (margins,
// row Kronecker product, penalties S_i ⊗ I, the constraint of ti or of te).
static SmoothBasis build_tensor_basis(const std::vector<std::vector<double>> &x, const std::vector<intptr_t> &k,
                                      bool interaction)
{
	using namespace Eigen;

	const char *fn = interaction ? "ti()" : "te()";
	intptr_t d = (intptr_t) x.size();
	if (d < 2 || (intptr_t) k.size() != d) {
		throw error("A tensor product smooth % needs at least two margins, with one basis dimension each", fn);
	}
	intptr_t n = (intptr_t) x[0].size();
	if (n == 0) {
		throw error("Cannot build smooth basis from empty data");
	}

	SmoothBasis sb;
	sb.type = interaction ? "ti" : "te";
	std::vector<Matrix<double>> B(d), S_marg(d);
	intptr_t K = 1, K_eff = 1;
	for (intptr_t i = 0; i < d; i++)
	{
		if (k[i] < 3) {
			throw error("Cubic regression spline margin requires k >= 3 (got %)", k[i]);
		}
		if ((intptr_t) x[i].size() != n) {
			throw error("The margins of a tensor product smooth must have the same number of observations");
		}
		auto knots_vec = place_knots_at_quantiles(x[i], k[i]);
		auto cm = build_cr_matrices(knots_vec);
		B[i] = evaluate_cr_basis(x[i], knots_vec, cm.F);
		S_marg[i] = cm.S;

		SmoothBasis mg;
		mg.type = "cr";
		mg.k = k[i];
		mg.k_eff = k[i];
		mg.penalty_rank = k[i] - 2;
		mg.null_dim = 2;
		mg.knots = Array<double>(k[i], 0.0);
		for (intptr_t j = 0; j < k[i]; j++) mg.knots[j] = knots_vec[j];
		mg.F_deriv2 = to_array(cm.F);

		if (interaction)
		{
			// mgcv's ti(): each margin goes through smoothCon(absorb.cons =
			// TRUE), so it is centred over the data before the product. (Its
			// scale.penalty factor there is irrelevant: the tensor penalties
			// are rescaled again below.)
			Matrix<double> Zi = constraint_null_space(B[i]);
			B[i] = B[i] * Zi;
			S_marg[i] = Zi.transpose() * S_marg[i] * Zi;
			mg.k_eff = k[i] - 1;
			mg.null_dim = 1;
			mg.Z_absorb = to_array(Zi);
		}
		sb.margins.push_back(std::move(mg));
		K *= k[i];
		K_eff *= B[i].cols();
	}

	// Tensor basis and penalties. mgcv first divides each marginal penalty
	// by its largest eigenvalue; that is undone by scale.penalty below, which
	// rescales each penalty independently, so it is omitted here.
	Matrix<double> X_raw = row_kronecker(B);
	sb.k = K;
	sb.null_dim = 1;
	for (auto &mg : sb.margins) sb.null_dim *= mg.null_dim;   // products of the margins' null spaces
	Matrix<double> Z;
	if (interaction)
	{
		// The centred margins already make the term identifiable: no
		// constraint on the product (mgcv sets C to a 0-row matrix).
		sb.k_eff = K_eff;
		sb.penalty_rank = K_eff - sb.null_dim;
	}
	else
	{
		Z = constraint_null_space(X_raw);
		sb.k_eff = K - 1;
		sb.penalty_rank = K - sb.null_dim;
	}

	for (intptr_t i = 0; i < d; i++)
	{
		Matrix<double> S = Matrix<double>::Ones(1, 1);
		for (intptr_t j = 0; j < d; j++)
		{
			intptr_t kj = S_marg[j].rows();
			Matrix<double> F = (i == j) ? S_marg[j] : Matrix<double>(Matrix<double>::Identity(kj, kj));
			Matrix<double> P(S.rows() * F.rows(), S.cols() * F.cols());
			for (intptr_t a = 0; a < S.rows(); a++) {
				for (intptr_t b = 0; b < S.cols(); b++) {
					P.block(a * F.rows(), b * F.cols(), F.rows(), F.cols()) = S(a, b) * F;
				}
			}
			S = std::move(P);
		}
		S = 0.5 * (S + S.transpose()).eval();
		sb.S_scale.push_back(penalty_scale(X_raw, S));
		sb.S.push_back(interaction ? to_array(S) : to_array(Z.transpose() * S * Z));
	}

	if (interaction)
	{
		sb.B = to_array(X_raw);
	}
	else
	{
		sb.B = to_array(X_raw * Z);
		sb.Z_absorb = to_array(Z);
	}
	return sb;
}


SmoothBasis build_te_basis(const std::vector<std::vector<double>> &x, const std::vector<intptr_t> &k)
{
	return build_tensor_basis(x, k, false);
}


SmoothBasis build_ti_basis(const std::vector<std::vector<double>> &x, const std::vector<intptr_t> &k)
{
	return build_tensor_basis(x, k, true);
}


Array<double> SmoothBasis::predict(const std::vector<std::vector<double>> &x_new) const
{
	using namespace Eigen;

	if (!is_tensor())
	{
		if (x_new.size() != 1) {
			throw error("Smooth basis '%' takes one covariate (got %)", type, (intptr_t) x_new.size());
		}
		return predict(x_new[0]);
	}
	if (x_new.size() != margins.size()) {
		throw error("Tensor product smooth takes % covariates (got %)", (intptr_t) margins.size(), (intptr_t) x_new.size());
	}
	// Each margin's raw basis, centred with its own constraint for ti(); then
	// the row-wise product, constrained as a whole for te() (mgcv's
	// Predict.matrix.tensor.smooth, then PredictMat; adapted from mgcv 1.9-3,
	// Copyright (C) Simon N. Wood, GNU GPL version 2 or later, see the header).
	std::vector<Matrix<double>> B(margins.size());
	for (size_t i = 0; i < margins.size(); i++)
	{
		if (x_new[i].size() != x_new[0].size()) {
			throw error("Tensor product smooth: covariates of different lengths");
		}
		B[i] = evaluate_margin(margins[i], x_new[i]);
		auto &mg = margins[i];
		if (mg.Z_absorb.size() > 0)
		{
			Map<const Matrix<double>> Zi(mg.Z_absorb.data(), mg.k, mg.k_eff);
			B[i] = B[i] * Zi;
		}
	}
	Matrix<double> T = row_kronecker(B);
	if (Z_absorb.size() == 0) return to_array(T);
	Map<const Matrix<double>> Z(Z_absorb.data(), k, k_eff);
	return to_array(T * Z);
}


// =====================================================================
// Random smooth (bs="fs", xt="cr"): mgcv's factor-smooth interaction
// =====================================================================
//
// Adapted from smooth.construct.fs.smooth.spec and nat.param (type 1, with
// unit.fnorm) of mgcv 1.9-3 (Copyright (C) Simon N. Wood; GNU GPL version 2 or
// later; see the header): the same steps, written anew with Eigen. The null
// space of the penalty is taken in the rotation that mgcv's eigen() returns
// for it (see below), which mgcv's source does not state: it was established
// by comparison with smoothCon on many designs.
//
//   1. The uncentred "cr" basis of x on all the rows of the fit, B (n × K),
//      with its penalty S (rank K − 2, null space: the straight lines).
//   2. B = QR; the eigenvectors of R⁻ᵀSR⁻¹ give a basis of the curves in
//      which the penalty is diagonal: the K − 2 directions of its range,
//      each divided by the square root of its eigenvalue (so that the
//      wiggliness penalty becomes the identity there), and two directions
//      of its null space. P (K × K) maps the new coefficients to the raw
//      ones (values at the knots): X = B P.
//   3. unit.fnorm: the range columns of X are scaled together to a mean
//      square of 1 (the wiggliness penalty becomes D·I, D the square of
//      that factor), and so are the two null-space columns.
//   4. Each level of g gets its own copy of the K columns, zero outside its
//      rows, and there are three penalties, each the same on every level:
//      the wiggliness D·I on the range part, and a ridge on each of the two
//      null-space columns. No identifiability constraint.
//   5. scale.penalty: S_scale = ‖X‖∞² / ‖S‖₁ for each of the three.
//
// The null space of R⁻ᵀSR⁻¹ is two-dimensional, and the two ridges make the
// model depend on which orthogonal pair of directions spans it: mgcv takes
// what LAPACK's eigen() returns for its two zero eigenvalues. In exact
// arithmetic the tridiagonal reduction behind eigen() starts from the first
// coordinate, so one of these eigenvectors is the projection of e₁ on the
// null space; in terms of curves, the least-squares straight line through
// the first column of B (the cardinal function of the lowest knot) over the
// data, the other being the straight line orthogonal to it over the data.
// This is what smoothCon gives to rounding (checked on regular and
// irregular x, k = 5 to 10, after permuting the rows). Which of the two
// comes first (the second or the third smoothing parameter of mgcv) depends
// on the rounding of two eigenvalues near zero; here it is always the
// projection of e₁ first. The fit does not depend on that order.

// The factor (1 or -1) that gives the basis function f, with the values f_i
// at the observations, its conventional sign: going up the values of the
// covariate, the first value of f that exceeds rms(f) / π in absolute value
// is positive. `by_x` holds the rows in increasing order of the covariate.
//
// Such a value always exists, since the largest one is at least rms(f), and
// its sign is far above rounding. A weighted sum of the f_i would not do: the
// penalized functions are orthogonal over the data to the null space (a sum
// with linear weights is zero on the cubic basis) and nearly so to any smooth
// weight. Nor would the largest value (symmetric and antisymmetric functions
// reach it several times on a regular design) or the value at the lowest x
// alone (the second straight line of the cubic basis nearly vanishes there).
// Rounding matters only if a local extremum of |f| below that first value
// equals the limit to the last digits. An exact tie is impossible: the ratios
// f_i² / rms(f)² are algebraic numbers, and π is transcendental.
static double canonical_sign(const Eigen::Ref<const ColVector<double>> &f, const std::vector<intptr_t> &by_x)
{
	const double limit = f.norm() / (std::sqrt(double(f.size())) * M_PI);
	for (intptr_t i : by_x)
	{
		if (std::abs(f[i]) > limit) return f[i] < 0.0 ? -1.0 : 1.0;
	}
	return 1.0;   // f = 0
}


// The factor-smooth construction on top of a raw basis of x, shared by the
// cubic (build_fs_basis) and thin plate (build_fs_tp_basis) versions:
// adapted from smooth.construct.fs.smooth.spec and nat.param (type 1,
// unit.fnorm = TRUE) of mgcv 1.9-3 (see the header). x is the covariate,
// B (n × K) the raw basis over the rows of the fit, S (K × K) its penalty of
// rank K − M, and N (K × M) the raw coefficients of a basis of the penalty's
// null space (the polynomials it leaves unpenalized). Fills the basis (each
// row in its level's block of K columns), the 1 + M diagonal penalties
// (wiggliness, then one ridge per null-space direction) with mgcv's
// scale.penalty, and returns the K × K reparameterisation P (a level's block
// is B P).
//
// Signs. The eigenvectors of step 2 and the directions of the null space are
// defined up to their signs, which depend on the rounding of the compiled
// code (and, for the null space, on the first row of the data). The fit does
// not depend on them, but the model matrix, the coefficients and the exported
// data do, so each column is given the sign of canonical_sign() above. P
// carries the signs, so that prediction is consistent with the fit.
static Matrix<double> assemble_factor_smooth(SmoothBasis &sb, const std::vector<double> &x, Matrix<double> B,
                                             const Matrix<double> &S, const Matrix<double> &N,
                                             const Array<String> &levels, const std::vector<intptr_t> &level_index,
                                             const char *basis_name)
{
	using namespace Eigen;
	const intptr_t n = B.rows();
	const intptr_t k = B.cols();
	const intptr_t M = N.cols();
	const intptr_t r = k - M;   // rank of the penalty
	const intptr_t J = levels.size();

	// 2. B = QR; RSR = R⁻ᵀ S R⁻¹.
	HouseholderQR<Matrix<double>> qr(B);
	Matrix<double> R = qr.matrixQR().topRows(k).triangularView<Upper>();
	for (intptr_t i = 0; i < k; i++)
	{
		if (!(std::abs(R(i, i)) > 1e-12 * std::abs(R(0, 0)))) {
			throw error("The basis of the random smooth is rank deficient (too few distinct values of the "
			            "covariate for k = %)", k);
		}
	}
	auto Rt = R.transpose().triangularView<Lower>();
	Matrix<double> A = Rt.solve(S);                          // R⁻ᵀ S
	Matrix<double> RSR = Rt.solve(Matrix<double>(A.transpose())).transpose();   // R⁻ᵀ S R⁻¹
	RSR = 0.5 * (RSR + RSR.transpose()).eval();
	SelfAdjointEigenSolver<Matrix<double>> es(RSR);

	// Range part, by decreasing eigenvalue (mgcv's order): columns e_i / √d_i.
	Matrix<double> C(k, k);     // in Q coordinates: X = Q C
	for (intptr_t j = 0; j < r; j++)
	{
		intptr_t e = k - 1 - j;
		double d = es.eigenvalues()[e];
		if (!(d > 0)) throw error("Random smooth: the penalty of the % basis is not positive semi-definite", basis_name);
		C.col(j) = es.eigenvectors().col(e) / std::sqrt(d);
	}

	// Null space, exactly: R N in Q coordinates. Orthonormal basis U (k × M)
	// of it. With M = 2 (the straight lines of the cubic basis), the first
	// direction is the projection of e₁ on the plane and the second its
	// orthogonal complement (see above); with M = 1 (the constant
	// of the thin plate basis with m = 1) the direction is unique. The signs
	// are fixed below.
	{
		Matrix<double> Nq = R * N;
		HouseholderQR<Matrix<double>> qn(Nq);
		Matrix<double> U = qn.householderQ() * Matrix<double>::Identity(k, M);
		if (M == 2)
		{
			Vector2d a(U(0, 0), U(0, 1));   // U' e₁
			double na = a.norm();
			Vector2d u1 = (na > 1e-10) ? Vector2d(a / na) : Vector2d(1.0, 0.0);
			Vector2d u2(-u1[1], u1[0]);
			C.col(r) = U * u1;
			C.col(r + 1) = U * u2;
		}
		else
		{
			for (intptr_t j = 0; j < M; j++) C.col(r + j) = U.col(j);
		}
	}

	// P = R⁻¹ C, X = B P.
	auto Ru = R.triangularView<Upper>();
	Matrix<double> P = Ru.solve(C);
	Matrix<double> Xb = B * P;

	// The conventional signs.
	{
		std::vector<intptr_t> by_x((size_t) n);
		std::iota(by_x.begin(), by_x.end(), 0);
		std::stable_sort(by_x.begin(), by_x.end(), [&](intptr_t a, intptr_t b) { return x[(size_t) a] < x[(size_t) b]; });
		for (intptr_t j = 0; j < k; j++)
		{
			const double sign = canonical_sign(Xb.col(j), by_x);
			Xb.col(j) *= sign;
			P.col(j) *= sign;
		}
	}

	// 3. unit.fnorm.
	double D = 1.0;
	{
		double ms = Xb.leftCols(r).squaredNorm() / double(n * r);
		double scale = 1.0 / std::sqrt(ms);
		Xb.leftCols(r) *= scale;
		P.leftCols(r) *= scale;
		D = scale * scale;
		double msn = Xb.rightCols(M).squaredNorm() / double(n * M);
		double scalef = 1.0 / std::sqrt(msn);
		Xb.rightCols(M) *= scalef;
		P.rightCols(M) *= scalef;
	}

	sb.type = "fs";
	sb.k = k;
	sb.k_eff = k * J;
	sb.penalty_rank = r * J;
	sb.null_dim = 0;
	sb.levels = levels;

	// 4. Basis: each row in its level's block.
	sb.B = Array<double>(n, sb.k_eff, 0.0);
	double max_row_sum = 0.0;
	for (intptr_t i = 0; i < n; i++)
	{
		intptr_t l = level_index[(size_t) i];
		if (l < 0 || l >= J) throw error("Random smooth: level index out of range");
		double rs = 0.0;
		for (intptr_t j = 0; j < k; j++)
		{
			sb.B(i, l * k + j) = Xb(i, j);
			rs += std::abs(Xb(i, j));
		}
		max_row_sum = std::max(max_row_sum, rs);
	}

	// Penalties: wiggliness, then the ridges on the null-space columns.
	for (intptr_t m = 0; m <= M; m++)
	{
		Array<double> Sm(sb.k_eff, sb.k_eff, 0.0);
		for (intptr_t l = 0; l < J; l++)
		{
			if (m == 0) {
				for (intptr_t j = 0; j < r; j++) Sm(l * k + j, l * k + j) = D;
			}
			else {
				Sm(l * k + r + m - 1, l * k + r + m - 1) = 1.0;
			}
		}
		sb.S.push_back(std::move(Sm));
		// 5. scale.penalty: ‖X‖∞² / ‖S‖₁ (‖S‖₁ = D or 1, the matrices being diagonal).
		double norm1 = (m == 0) ? D : 1.0;
		sb.S_scale.push_back(max_row_sum > 0.0 ? max_row_sum * max_row_sum / norm1 : 1.0);
		sb.penalty_diag.push_back(norm1 * sb.S_scale.back());
	}
	return P;
}

SmoothBasis build_fs_basis(const std::vector<double> &x, const Array<String> &levels,
                           const std::vector<intptr_t> &level_index, intptr_t k)
{
	if (k < 3) {
		throw error("Cubic regression spline requires k >= 3 (got %)", k);
	}
	const intptr_t n = (intptr_t) x.size();
	const intptr_t J = levels.size();
	if (n == 0 || J == 0) {
		throw error("Cannot build a random smooth from empty data");
	}
	if ((intptr_t) level_index.size() != n) {
		throw error("Random smooth: one level per observation expected");
	}

	auto knots_vec = place_knots_at_quantiles(x, k);
	auto cm = build_cr_matrices(knots_vec);
	Matrix<double> B = evaluate_cr_basis(x, knots_vec, cm.F);   // n × K

	// The straight lines 1 and x: the cr basis reproduces them with the raw
	// coefficients 1 and the knots.
	Matrix<double> N(k, 2);
	for (intptr_t i = 0; i < k; i++) { N(i, 0) = 1.0; N(i, 1) = knots_vec[(size_t) i]; }

	SmoothBasis sb;
	Matrix<double> P = assemble_factor_smooth(sb, x, std::move(B), cm.S, N, levels, level_index, "cubic");
	sb.fs_base = "cr";
	sb.knots = Array<double>(k, 0.0);
	for (intptr_t i = 0; i < k; i++) sb.knots[i] = knots_vec[(size_t) i];
	sb.F_deriv2 = to_array(cm.F);
	sb.Z_absorb = to_array(P);   // the reparameterisation P (k × k): a level's block is B_raw P
	sb.mean = vector_mean_local(x);
	return sb;
}


// =====================================================================
// Thin plate regression splines (one covariate)
// =====================================================================
//
// Wood, S. N. (2003). Thin plate regression splines. Journal of the Royal
// Statistical Society, Series B 65(1), 95-114. For one covariate and a
// penalty on the m-th derivative (2m > 1), the thin plate spline through
// the knots u_1 ... u_n is f(x) = Σ_j δ_j η(|x − u_j|) + Σ_p α_p x^p
// (p < m), with T'δ = 0 (T_jp = u_j^p) and penalty δ'Eδ, E_ij = η(|u_i − u_j|),
// η(r) = Γ(1/2 − m) / (2^{2m} √π (m − 1)!) r^{2m−1} (−r/2 for m = 1). The
// regression spline truncates E to its k largest eigenvalues in absolute
// value, E ≈ U_k D_k U_k', puts δ = U_k δ_k, and absorbs the constraint
// T'U_k δ_k = 0 through δ_k = Z δ_z with Z (k × (k − M)) an orthonormal
// basis of the complement of U_k'T: the basis is [E(x, u) U_k Z, T(x)],
// penalty Z'D_k Z on the first k − M coefficients, M = m.
//
// Reimplements the method of mgcv 1.9-3 (smooth.construct.tp.smooth.spec,
// Copyright (C) Simon N. Wood, GNU GPL version 2 or later; see the header)
// with its conventions: x and the knots are shifted by the mean of x over
// the rows of the fit, the knots are the distinct values of x (more than
// 2,000: see thin_plate_knots), the eigenvectors of the k largest
// eigenvalues in absolute value are kept. mgcv's C routine (construct_tprs)
// was not read; its basis spans the same space with the same penalty
// (checked on its model matrices), which is all the factor-smooth
// reparameterisation depends on when the null space has dimension 1. The
// k leading eigenvectors are computed by a full decomposition, or with more
// than 300 knots by subspace iteration (mgcv uses Lanczos iterations); the
// eigenvectors agree to rounding.

namespace {

static double thin_plate_eta(double r, intptr_t m)
{
	// d = 1: η(r) = Γ(1/2 − m) / (2^{2m} √π (m − 1)!) r^{2m−1}.
	double c = std::tgamma(0.5 - double(m)) / (std::pow(2.0, 2.0 * double(m)) * std::sqrt(M_PI) * std::tgamma(double(m)));
	return c * std::pow(r, double(2 * m - 1));
}

// [η(|x_i − u_j|) ... , x_i^p ...] W for the rows of xs (shifted x), with
// u the shifted knots and W ((n_u + M) × K), in blocks of rows.
static Matrix<double> thin_plate_rows(const std::vector<double> &xs, const std::vector<double> &us, intptr_t m,
                                      const Matrix<double> &W)
{
	const intptr_t n = (intptr_t) xs.size(), nu = (intptr_t) us.size(), K = W.cols(), M = m;
	Matrix<double> out(n, K);
	const intptr_t chunk = 512;
	Matrix<double> E;
	for (intptr_t i0 = 0; i0 < n; i0 += chunk)
	{
		const intptr_t nc = std::min(chunk, n - i0);
		E.resize(nc, nu + M);
		for (intptr_t i = 0; i < nc; i++)
		{
			const double xv = xs[(size_t) (i0 + i)];
			for (intptr_t j = 0; j < nu; j++) E(i, j) = thin_plate_eta(std::abs(xv - us[(size_t) j]), m);
			double pw = 1.0;
			for (intptr_t p = 0; p < M; p++) { E(i, nu + p) = pw; pw *= xv; }
		}
		out.middleRows(i0, nc).noalias() = E * W;
	}
	return out;
}

// The k eigenpairs of the symmetric E with the largest eigenvalues in
// absolute value, in decreasing order of |eigenvalue|, by subspace iteration
// with Rayleigh-Ritz projection on a block of p = k + max(10, k) vectors
// (Golub & Van Loan 2013, §8.2.4 and §10.1): about n² p operations per
// iteration instead of the n³ of a full decomposition, for many knots.
// Converged when every residual ‖E u_j − d_j u_j‖ is below 1e-13 |d_1|; false
// if it does not converge (the caller then uses the full decomposition).
// The starting block is a fixed pseudo-random one, so that the result does
// not change between runs.
static bool leading_eigenpairs(const Matrix<double> &E, intptr_t k, Matrix<double> &U, ColVector<double> &D)
{
	using namespace Eigen;
	const intptr_t n = E.rows();
	const intptr_t p = std::min(n, k + std::max<intptr_t>(10, k));
	if (p >= n) return false;
	std::mt19937 gen(20031);
	Matrix<double> Q(n, p);
	for (intptr_t j = 0; j < p; j++)
		for (intptr_t i = 0; i < n; i++) Q(i, j) = double(gen()) / 4294967296.0 - 0.5;
	Q = HouseholderQR<Matrix<double>>(Q).householderQ() * Matrix<double>::Identity(n, p);
	Matrix<double> Z(n, p);
	for (int iter = 0; iter < 1000; iter++)
	{
		Z.noalias() = E * Q;
		Matrix<double> H = Q.transpose() * Z;
		H = 0.5 * (H + H.transpose()).eval();
		SelfAdjointEigenSolver<Matrix<double>> es(H);
		if (es.info() != Success) return false;
		std::vector<intptr_t> order((size_t) p);
		std::iota(order.begin(), order.end(), 0);
		std::stable_sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) {
			return std::abs(es.eigenvalues()[a]) > std::abs(es.eigenvalues()[b]);
		});
		Matrix<double> W(p, p);
		ColVector<double> theta(p);
		for (intptr_t j = 0; j < p; j++)
		{
			W.col(j) = es.eigenvectors().col(order[(size_t) j]);
			theta[j] = es.eigenvalues()[order[(size_t) j]];
		}
		Q = Q * W;   // Ritz vectors
		Z = Z * W;   // E times them
		double worst = 0.0;
		for (intptr_t j = 0; j < k; j++) worst = std::max(worst, (Z.col(j) - theta[j] * Q.col(j)).norm());
		if (worst <= 1e-13 * std::abs(theta[0]))
		{
			U = Q.leftCols(k);
			D = theta.head(k);
			return true;
		}
		Q = HouseholderQR<Matrix<double>>(Z).householderQ() * Matrix<double>::Identity(n, p);
	}
	return false;
}

} // anonymous namespace


std::vector<double> thin_plate_knots(const std::vector<double> &x, intptr_t max_knots)
{
	std::vector<double> u(x.begin(), x.end());
	std::sort(u.begin(), u.end());
	u.erase(std::unique(u.begin(), u.end()), u.end());
	const intptr_t nu = (intptr_t) u.size();
	if (max_knots < 2 || nu <= max_knots) return u;
	std::vector<double> sel((size_t) max_knots);
	const double step = double(nu - 1) / double(max_knots - 1);
	for (intptr_t i = 0; i < max_knots; i++)
	{
		intptr_t idx = (intptr_t) std::llround(double(i) * step);
		sel[(size_t) i] = u[(size_t) std::min(idx, nu - 1)];
	}
	return sel;
}


// The random smooth on the thin plate basis with m = 1: the basis above
// (M = 1, T = 1), then the factor-smooth construction of build_fs_basis
// (adapted from mgcv, see assemble_factor_smooth), whose null space is the
// constant alone: one ridge, on a column of ones (±1 after unit.fnorm).
SmoothBasis build_fs_tp_basis(const std::vector<double> &x, const Array<String> &levels,
                              const std::vector<intptr_t> &level_index, intptr_t k,
                              const std::vector<double> &knots_in)
{
	using namespace Eigen;
	const intptr_t m = 1, M = 1;
	if (k < M + 1) {
		throw error("The thin plate random smooth requires k >= % (got %)", M + 1, k);
	}
	const intptr_t n = (intptr_t) x.size();
	const intptr_t J = levels.size();
	if (n == 0 || J == 0) {
		throw error("Cannot build a random smooth from empty data");
	}
	if ((intptr_t) level_index.size() != n) {
		throw error("Random smooth: one level per observation expected");
	}

	std::vector<double> knots = knots_in.empty() ? thin_plate_knots(x) : knots_in;
	const intptr_t nu = (intptr_t) knots.size();
	if (nu < k) {
		throw error("The random smooth has k = % but its covariate has only % distinct values: lower k", k, nu);
	}

	// Shift by the mean of x (as mgcv's mean(), in long double with a
	// second pass).
	long double acc = 0.0L;
	for (double v : x) acc += v;
	long double mu = acc / (long double) n;
	long double corr = 0.0L;
	for (double v : x) corr += (long double) v - mu;
	const double shift = (double) (mu + corr / (long double) n);
	std::vector<double> xs((size_t) n), us((size_t) nu);
	for (intptr_t i = 0; i < n; i++) xs[(size_t) i] = x[(size_t) i] - shift;
	for (intptr_t j = 0; j < nu; j++) us[(size_t) j] = knots[(size_t) j] - shift;

	// E and its k eigenvectors of largest |eigenvalue|.
	Matrix<double> E(nu, nu);
	for (intptr_t i = 0; i < nu; i++)
		for (intptr_t j = 0; j <= i; j++)
			E(i, j) = E(j, i) = thin_plate_eta(std::abs(us[(size_t) i] - us[(size_t) j]), m);
	// With many knots, subspace iteration (the full decomposition of 2,000
	// knots takes seconds); otherwise, or if it does not converge, the full
	// decomposition.
	Matrix<double> Uk(nu, k);
	ColVector<double> Dk(k);
	if (!(nu > 300 && leading_eigenpairs(E, k, Uk, Dk)))
	{
		SelfAdjointEigenSolver<Matrix<double>> es(E);
		if (es.info() != Success) throw error("The thin plate basis of the random smooth could not be computed");
		std::vector<intptr_t> order((size_t) nu);
		std::iota(order.begin(), order.end(), 0);
		std::stable_sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) {
			return std::abs(es.eigenvalues()[a]) > std::abs(es.eigenvalues()[b]);
		});
		for (intptr_t j = 0; j < k; j++)
		{
			Uk.col(j) = es.eigenvectors().col(order[(size_t) j]);
			Dk[j] = es.eigenvalues()[order[(size_t) j]];
		}
	}

	// Constraint T'U_k δ_k = 0: Z = the last k − M columns of the Q of U_k'T.
	Matrix<double> T(nu, M);
	for (intptr_t j = 0; j < nu; j++)
	{
		double pw = 1.0;
		for (intptr_t p = 0; p < M; p++) { T(j, p) = pw; pw *= us[(size_t) j]; }
	}
	Matrix<double> UtT = Uk.transpose() * T;
	HouseholderQR<Matrix<double>> qz(UtT);
	Matrix<double> Qz = qz.householderQ();
	Matrix<double> Z = Qz.rightCols(k - M);

	// UZ: [E(x, u) | T(x)] UZ = [E(x, u) U_k Z | T(x)].
	Matrix<double> UZ = Matrix<double>::Zero(nu + M, k);
	UZ.topLeftCorner(nu, k - M) = Uk * Z;
	for (intptr_t p = 0; p < M; p++) UZ(nu + p, k - M + p) = 1.0;
	Matrix<double> S = Matrix<double>::Zero(k, k);
	S.topLeftCorner(k - M, k - M) = Z.transpose() * Dk.asDiagonal() * Z;
	S = 0.5 * (S + S.transpose()).eval();

	Matrix<double> B = thin_plate_rows(xs, us, m, UZ);   // n × K
	Matrix<double> N = Matrix<double>::Zero(k, M);
	for (intptr_t p = 0; p < M; p++) N(k - M + p, p) = 1.0;

	SmoothBasis sb;
	Matrix<double> P = assemble_factor_smooth(sb, x, std::move(B), S, N, levels, level_index, "thin plate");
	sb.fs_base = "tp";
	sb.p_order = m;
	sb.shift = shift;
	sb.knots = Array<double>(nu, 0.0);
	for (intptr_t j = 0; j < nu; j++) sb.knots[j] = knots[(size_t) j];
	sb.Z_absorb = to_array(Matrix<double>(UZ * P));   // W ((n_u + M) × K): a level's block is [E | T] W
	sb.mean = vector_mean_local(x);
	return sb;
}


Array<double> SmoothBasis::predict_factor_smooth(const std::vector<double> &x_new,
                                                 const std::vector<intptr_t> &level_new) const
{
	using namespace Eigen;
	if (type != "fs") throw error("Internal error: not a random smooth basis");
	const intptr_t n = (intptr_t) x_new.size();
	Array<double> out(n, k_eff, 0.0);
	if (n == 0) return out;
	Matrix<double> Xb;
	if (is_thin_plate())
	{
		// [η(|x − u_j|) ..., 1] W, x and the knots shifted.
		const intptr_t nu = knots.size(), M = p_order;
		if (M < 1 || Z_absorb.nrow() != nu + M || Z_absorb.ncol() != k) {
			throw error("The thin plate random smooth has no valid basis data: refit the model");
		}
		std::vector<double> xs((size_t) n), us((size_t) nu);
		for (intptr_t i = 0; i < n; i++) xs[(size_t) i] = x_new[(size_t) i] - shift;
		for (intptr_t j = 0; j < nu; j++) us[(size_t) j] = knots[j] - shift;
		Map<const Matrix<double>> W(Z_absorb.data(), nu + M, k);
		Xb = thin_plate_rows(xs, us, p_order, Matrix<double>(W));
	}
	else
	{
		Matrix<double> Braw = evaluate_margin(*this, x_new);   // n × k (the raw cr basis)
		Map<const Matrix<double>> P(Z_absorb.data(), k, k);
		Xb = Braw * P;
	}
	const intptr_t J = k > 0 ? k_eff / k : 0;
	for (intptr_t i = 0; i < n; i++)
	{
		intptr_t l = level_new[(size_t) i];
		if (l < 0 || l >= J) continue;   // a level not seen in the fit: zero
		for (intptr_t j = 0; j < k; j++) out(i, l * k + j) = Xb(i, j);
	}
	return out;
}


// =====================================================================
// Random-effect basis (bs="re")
// =====================================================================

SmoothBasis build_re_basis(const Array<String> &levels,
                           const std::vector<intptr_t> &indices,
                           intptr_t nobs,
                           const std::vector<double> &slope_values)
{
	using namespace Eigen;

	intptr_t J = levels.size();
	bool has_slope = !slope_values.empty();

	// B: n × J. Random intercepts: B[i,j] = 1 if obs i belongs to level j.
	//            Random slopes:     B[i,j] = x_i if obs i belongs to level j.
	// S: J × J identity.
	//
	// No identifiability constraint in either case, as in mgcv: smooth.construct.re
	// sets an empty constraint matrix, and a numeric by-variable would drop the
	// centring constraint anyway. The identity penalty shrinks the random
	// intercepts/slopes towards zero, so a fixed intercept/slope alongside them
	// stays identifiable.
	SmoothBasis sb;
	sb.type = "re";
	sb.variable = "";    // set by caller after construction
	sb.levels = levels;  // preserved for predict-time level lookup
	sb.k = J;
	sb.k_eff = J;
	sb.penalty_rank = J;
	sb.null_dim = 0;

	sb.B = Array<double>(nobs, J, 0.0);
	for (intptr_t i = 0; i < nobs; i++) {
		sb.B(i, indices[i]) = has_slope ? slope_values[i] : 1.0;
	}

	Array<double> S(J, J, 0.0);
	for (intptr_t j = 0; j < J; j++) {
		S(j, j) = 1.0;
	}
	sb.S.push_back(std::move(S));
	sb.S_scale.push_back(1.0);

	// Knots, F_deriv2, Z_absorb: not applicable for re basis (left empty).

	return sb;
}


} // namespace phonometrica::stats
