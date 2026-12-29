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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <utility>

#include <boost/math/distributions/students_t.hpp>

#include <phon/gui/eda_loess.hpp>

namespace phonometrica::eda {

namespace {

// The weights of the local fit at x0, l_j for j in [lo, hi): the fit at x0 is sum_j l_j y_j. xs is sorted.
struct LocalWeights
{
	size_t lo = 0, hi = 0;
	std::vector<double> l;
};

// Solve the small symmetric system A c = e1 (Gaussian elimination with partial pivoting). Returns false if A is
// (nearly) singular.
bool solve_first_column(std::vector<double> A, int p, std::vector<double> &c)
{
	std::vector<double> b(size_t(p), 0.0);
	b[0] = 1.0;
	double scale = 0;
	for (double v : A) scale = std::max(scale, std::abs(v));
	if (scale <= 0) return false;
	for (int k = 0; k < p; k++)
	{
		int piv = k;
		for (int i = k + 1; i < p; i++)
			if (std::abs(A[i * p + k]) > std::abs(A[piv * p + k])) piv = i;
		if (std::abs(A[piv * p + k]) <= 1e-12 * scale) return false;
		if (piv != k)
		{
			for (int j = 0; j < p; j++) std::swap(A[k * p + j], A[piv * p + j]);
			std::swap(b[k], b[piv]);
		}
		for (int i = k + 1; i < p; i++)
		{
			double f = A[i * p + k] / A[k * p + k];
			for (int j = k; j < p; j++) A[i * p + j] -= f * A[k * p + j];
			b[i] -= f * b[k];
		}
	}
	c.assign(size_t(p), 0.0);
	for (int k = p - 1; k >= 0; k--)
	{
		double s = b[k];
		for (int j = k + 1; j < p; j++) s -= A[k * p + j] * c[j];
		c[k] = s / A[k * p + k];
	}
	return true;
}

LocalWeights local_weights(const std::vector<double> &xs, double x0, size_t q, int degree)
{
	const size_t n = xs.size();
	LocalWeights out;

	// The q nearest neighbours of x0: a window of the sorted values, grown on the closer side.
	size_t pos = size_t(std::lower_bound(xs.begin(), xs.end(), x0) - xs.begin());
	size_t lo = pos, hi = pos;
	while (hi - lo < q)
	{
		if (lo == 0) hi++;
		else if (hi == n) lo--;
		else if (x0 - xs[lo - 1] <= xs[hi] - x0) lo--;
		else hi++;
	}
	double h = std::max(x0 - xs[lo], xs[hi - 1] - x0);
	out.lo = lo;
	out.hi = hi;
	out.l.assign(hi - lo, 0.0);

	// Tricube weights. With h = 0 (all the neighbours at x0), they all weigh the same and the fit is their mean.
	std::vector<double> w(hi - lo);
	for (size_t j = lo; j < hi; j++)
	{
		if (h <= 0) { w[j - lo] = 1.0; continue; }
		double d = std::abs(xs[j] - x0) / h;
		w[j - lo] = (d < 1) ? std::pow(1.0 - d * d * d, 3) : 0.0;
	}

	// Weighted least squares on the basis 1, u, u², u = (x - x0) / h: the fit at x0 is the intercept, so the weights
	// are l_j = w_j b_j·c with (X'WX) c = e1. Lower the degree if the local design is singular (few distinct x).
	for (int p = (h > 0 ? degree + 1 : 1); p >= 1; p--)
	{
		std::vector<double> A(size_t(p * p), 0.0);
		for (size_t j = lo; j < hi; j++)
		{
			double wj = w[j - lo];
			if (wj == 0) continue;
			double u = (h > 0) ? (xs[j] - x0) / h : 0.0;
			double b[3] = { 1.0, u, u * u };
			for (int r = 0; r < p; r++)
				for (int s = 0; s < p; s++)
					A[r * p + s] += wj * b[r] * b[s];
		}
		std::vector<double> c;
		if (!solve_first_column(A, p, c)) continue;
		for (size_t j = lo; j < hi; j++)
		{
			double u = (h > 0) ? (xs[j] - x0) / h : 0.0;
			double b[3] = { 1.0, u, u * u };
			double s = 0;
			for (int r = 0; r < p; r++) s += b[r] * c[r];
			out.l[j - lo] = w[j - lo] * s;
		}
		return out;
	}
	out.l.clear();
	return out;
}

} // namespace


LoessCurve loess(const std::vector<double> &x, const std::vector<double> &y, const LoessOptions &options,
                 const std::vector<double> &at)
{
	LoessCurve curve;

	// Finite pairs, sorted by x.
	std::vector<std::pair<double, double>> pts;
	for (size_t i = 0; i < std::min(x.size(), y.size()); i++)
		if (std::isfinite(x[i]) && std::isfinite(y[i])) pts.emplace_back(x[i], y[i]);
	std::sort(pts.begin(), pts.end());
	const size_t n = pts.size();
	const int degree = std::clamp(options.degree, 1, 2);
	if (n < size_t(degree + 2) || pts.front().first >= pts.back().first) return curve;

	std::vector<double> xs(n), ys(n);
	for (size_t i = 0; i < n; i++) { xs[i] = pts[i].first; ys[i] = pts[i].second; }

	const double span = std::clamp(options.span, 1e-6, 1.0);
	size_t q = size_t(std::floor(double(n) * span));
	q = std::clamp(q, size_t(degree + 1), n);

	// ── Residual scale: from the local fits at the points (all of them, or a regular subsample) ──
	size_t m = std::min(n, size_t(std::max(1, options.max_points_for_scale)));
	double rss = 0, tr = 0, trll = 0;
	size_t used = 0;
	for (size_t k = 0; k < m; k++)
	{
		size_t i = (m == n) ? k : size_t((double(k) + 0.5) * double(n) / double(m));
		auto lw = local_weights(xs, xs[i], q, degree);
		if (lw.l.empty()) continue;
		double fit = 0, ll = 0;
		for (size_t j = lw.lo; j < lw.hi; j++)
		{
			double lj = lw.l[j - lw.lo];
			fit += lj * ys[j];
			ll += lj * lj;
		}
		double r = ys[i] - fit;
		rss += r * r;
		trll += ll;
		if (i >= lw.lo && i < lw.hi) tr += lw.l[i - lw.lo];
		used++;
	}
	if (used == 0) return curve;
	double scale_up = double(n) / double(used);
	rss *= scale_up;
	tr *= scale_up;
	trll *= scale_up;
	curve.trace_hat = tr;
	curve.one_delta = double(n) - 2 * tr + trll;
	// With few points, the curve goes through all of them: the difference is then zero up to its rounding, on either side.
	if (curve.one_delta <= 1e-8 * double(n)) curve.one_delta = 0;
	curve.residual_scale = (curve.one_delta > 0) ? std::sqrt(rss / curve.one_delta) : 0.0;

	// No band without residual degrees of freedom. With a small fraction of one, the quantile is astronomically large, then
	// not representable (Boost throws an exception).
	double tq = 0;
	if (curve.one_delta >= 0.1)
	{
		boost::math::students_t dist(curve.one_delta);
		tq = boost::math::quantile(dist, 0.5 + std::clamp(options.level, 0.0, 0.9999) / 2.0);
	}

	// ── The curve ──
	std::vector<double> grid = at;
	if (grid.empty())
	{
		int g = std::max(2, options.grid);
		for (int k = 0; k < g; k++)
			grid.push_back(xs.front() + (xs.back() - xs.front()) * k / (g - 1));
	}
	for (double x0 : grid)
	{
		auto lw = local_weights(xs, x0, q, degree);
		if (lw.l.empty()) continue;
		double fit = 0, ll = 0;
		for (size_t j = lw.lo; j < lw.hi; j++)
		{
			double lj = lw.l[j - lw.lo];
			fit += lj * ys[j];
			ll += lj * lj;
		}
		double se = curve.residual_scale * std::sqrt(ll);
		curve.x.push_back(x0);
		curve.fit.push_back(fit);
		curve.se.push_back(se);
		curve.lower.push_back(fit - tq * se);
		curve.upper.push_back(fit + tq * se);
	}
	curve.valid = !curve.x.empty();
	return curve;
}

} // namespace phonometrica::eda
