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
 * random smooths s(x, g, bs = "fs", xt = "cr") (build_fs_basis, SmoothBasis::predict_factor_smooth) is adapted from   *
 * smooth.construct.fs.smooth.spec, nat.param (type 1, unit.fnorm) and Predict.matrix.fs.interaction; the penalty      *
 * scaling (penalty_scale) is translated from the scale.penalty block of smoothCon (R/smooth.r). The other parts       *
 * reimplement the method: the cubic regression spline basis (smooth.construct.cr.smooth.spec; Green & Silverman 1994; *
 * Wood 2017) with its default knots at quantiles of the unique covariate values (the same knots as place.knots) and   *
 * linear extrapolation beyond the outer knots (as mgcv's C routine crspl), the sum-to-zero constraint (smoothCon),    *
 * the uncentred basis of a numeric by-variable (smoothCon), random-effect smooths (smooth.construct.re.smooth.spec)   *
 * and the evaluation at new data (Predict.matrix), which follow mgcv's conventions. Validated against mgcv 1.9-3. See *
 * docs/about/acknowledgements.rst.                                                                                    *
 *                                                                                                                     *
 * References:                                                                                                         *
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
#include <set>
#include <phon/analysis/smooth.hpp>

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
SmoothBasis build_fs_basis(const std::vector<double> &x, const Array<String> &levels,
                           const std::vector<intptr_t> &level_index, intptr_t k)
{
	using namespace Eigen;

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
	Matrix<double> A = Rt.solve(cm.S);                       // R⁻ᵀ S
	Matrix<double> RSR = Rt.solve(Matrix<double>(A.transpose())).transpose();   // R⁻ᵀ S R⁻¹
	RSR = 0.5 * (RSR + RSR.transpose()).eval();
	SelfAdjointEigenSolver<Matrix<double>> es(RSR);
	const intptr_t r = k - 2;   // rank of the cr penalty

	// Range part, by decreasing eigenvalue (mgcv's order): columns e_i / √d_i.
	Matrix<double> C(k, k);     // in Q coordinates: X = Q C
	for (intptr_t j = 0; j < r; j++)
	{
		intptr_t e = k - 1 - j;
		double d = es.eigenvalues()[e];
		if (!(d > 0)) throw error("Random smooth: the penalty of the cubic basis is not positive semi-definite");
		C.col(j) = es.eigenvectors().col(e) / std::sqrt(d);
	}

	// Null space, exactly: the raw coefficients of the straight lines 1 and x
	// are 1 and the knots (the cr basis reproduces them), R times those in Q
	// coordinates. Orthonormal basis U (k × 2) of that plane; the first
	// direction is the projection of e₁ on it, the second its orthogonal
	// complement in the plane.
	{
		Matrix<double> L(k, 2);
		for (intptr_t i = 0; i < k; i++) { L(i, 0) = 1.0; L(i, 1) = knots_vec[(size_t) i]; }
		Matrix<double> Nq = R * L;
		HouseholderQR<Matrix<double>> qn(Nq);
		Matrix<double> U = qn.householderQ() * Matrix<double>::Identity(k, 2);
		Vector2d a(U(0, 0), U(0, 1));   // U' e₁
		double na = a.norm();
		Vector2d u1 = (na > 1e-10) ? Vector2d(a / na) : Vector2d(1.0, 0.0);
		Vector2d u2(-u1[1], u1[0]);
		C.col(r) = U * u1;
		C.col(r + 1) = U * u2;
	}

	// P = R⁻¹ C, X = B P.
	auto Ru = R.triangularView<Upper>();
	Matrix<double> P = Ru.solve(C);
	Matrix<double> Xb = B * P;

	// 3. unit.fnorm.
	double D = 1.0;
	{
		double ms = Xb.leftCols(r).squaredNorm() / double(n * r);
		double scale = 1.0 / std::sqrt(ms);
		Xb.leftCols(r) *= scale;
		P.leftCols(r) *= scale;
		D = scale * scale;
		double msn = Xb.rightCols(2).squaredNorm() / double(n * 2);
		double scalef = 1.0 / std::sqrt(msn);
		Xb.rightCols(2) *= scalef;
		P.rightCols(2) *= scalef;
	}

	SmoothBasis sb;
	sb.type = "fs";
	sb.k = k;
	sb.k_eff = k * J;
	sb.penalty_rank = r * J;
	sb.null_dim = 0;
	sb.levels = levels;
	sb.knots = Array<double>(k, 0.0);
	for (intptr_t i = 0; i < k; i++) sb.knots[i] = knots_vec[(size_t) i];
	sb.F_deriv2 = to_array(cm.F);
	sb.Z_absorb = to_array(P);   // the reparameterisation P (k × k): a level's block is B_raw P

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

	// Penalties: wiggliness, then the ridges on the two null-space columns.
	for (int m = 0; m < 3; m++)
	{
		Array<double> S(sb.k_eff, sb.k_eff, 0.0);
		for (intptr_t l = 0; l < J; l++)
		{
			if (m == 0) {
				for (intptr_t j = 0; j < r; j++) S(l * k + j, l * k + j) = D;
			}
			else {
				S(l * k + r + m - 1, l * k + r + m - 1) = 1.0;
			}
		}
		sb.S.push_back(std::move(S));
		// 5. scale.penalty: ‖X‖∞² / ‖S‖₁ (‖S‖₁ = D or 1, the matrices being diagonal).
		double norm1 = (m == 0) ? D : 1.0;
		sb.S_scale.push_back(max_row_sum > 0.0 ? max_row_sum * max_row_sum / norm1 : 1.0);
		sb.penalty_diag.push_back(norm1 * sb.S_scale.back());
	}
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
	Matrix<double> Braw = evaluate_margin(*this, x_new);   // n × k (the raw cr basis)
	Map<const Matrix<double>> P(Z_absorb.data(), k, k);
	Matrix<double> Xb = Braw * P;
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
