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
 * Created: 16/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the pieces of the rule that integrates a Bayesian fit over its hyperparameters, shared by Bayesian GAMs    *
 * (regression.cpp, hyper_integrate) and Bayesian mixed models and dispersion families (mixed_model.cpp): densities    *
 * tabulated along the axes of the Gaussian approximation at the mode, a Latin hypercube drawn from their product,     *
 * a platform-independent normal stream, quantiles of a weighted sample. See audit A5b, "The integration rule of       *
 * mixed models".                                                                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_HYPER_RULE_HPP
#define PHONOMETRICA_HYPER_RULE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>
#include <random>
#include <utility>
#include <vector>
#include <phon/third_party/Eigen/Dense>

namespace phonometrica::stats {

// The log of a hyperparameter is not allowed a Laplace standard deviation
// above 5: beyond that a direction is flat as far as the data and the prior
// can tell, and the standardised coordinates would span absurd values.
inline constexpr double HYPER_MIN_CURVATURE = 1.0 / 25.0;

// One-dimensional density tabulated on a uniform grid, piecewise linear
// between the nodes: the proposal of one axis of the sampling rule, and the
// whole posterior of a single hyperparameter.
struct AxisDensity
{
	double z0 = 0, step = 1;
	std::vector<double> pdf, cdf;   // normalised: cdf.back() == 1
	// log of the trapezoid sum of exp(logdens) that pdf was divided by: the
	// integral of the density relative to its value at 0 (a log marginal
	// likelihood, with d = 1; fix batch 24).
	double log_total = std::numeric_limits<double>::quiet_NaN();

	// Tabulates exp(logdens(z)), where logdens(0) = 0 is the maximum, in steps
	// of `step` on each side of 0 until the log density has dropped by `drop`
	// (or |z| reaches zmax, or it stops being finite). False if nothing usable
	// was found on either side.
	//
	// one_sided: one side may be empty (the mode is on a bound of the
	// support and this axis leaves it): the density then starts at 0.
	bool tabulate(const std::function<double(double)> &logdens, double step_, double drop, double zmax,
	              bool one_sided = false)
	{
		step = step_;
		std::vector<double> left, right;
		for (int side = 0; side < 2; side++)
		{
			auto &v = side ? right : left;
			for (double z = step; z <= zmax + 1e-9; z += step)
			{
				double lp = logdens(side ? z : -z);
				if (!std::isfinite(lp)) break;
				v.push_back(std::exp(std::min(lp, 50.0)));
				if (lp < -drop) break;
			}
		}
		if (one_sided ? (left.empty() && right.empty()) : (left.empty() || right.empty())) return false;
		pdf.assign(left.rbegin(), left.rend());
		pdf.push_back(1.0);
		pdf.insert(pdf.end(), right.begin(), right.end());
		z0 = -step * (double) left.size();
		cdf.assign(pdf.size(), 0.0);
		for (size_t i = 1; i < pdf.size(); i++) cdf[i] = cdf[i - 1] + 0.5 * step * (pdf[i - 1] + pdf[i]);
		const double total = cdf.back();
		if (!(total > 0) || !std::isfinite(total)) return false;
		log_total = std::log(total);
		for (auto &v : pdf) v /= total;
		for (auto &v : cdf) v /= total;
		return true;
	}

	// Inverse CDF: within a cell the density is linear, so the CDF is quadratic.
	double quantile(double u) const
	{
		size_t i = (size_t) (std::upper_bound(cdf.begin(), cdf.end(), u) - cdf.begin());
		i = std::clamp<size_t>(i, 1, cdf.size() - 1) - 1;
		const double a = pdf[i], b = pdf[i + 1], target = (u - cdf[i]) / step;
		// a t + (b − a) t²/2 = target, t in [0, 1]
		double t;
		if (std::abs(b - a) < 1e-12 * (a + b))
			t = (a > 0) ? target / a : 0.5;
		else
			t = (-a + std::sqrt(std::max(0.0, a * a + 2.0 * (b - a) * target))) / (b - a);
		return z0 + step * ((double) i + std::clamp(t, 0.0, 1.0));
	}

	double density(double z) const
	{
		double x = (z - z0) / step;
		if (x < 0 || x > (double) (pdf.size() - 1)) return 0.0;
		size_t i = std::min((size_t) x, pdf.size() - 2);
		double t = x - (double) i;
		return pdf[i] + t * (pdf[i + 1] - pdf[i]);
	}
};

// Standard normal deviates from the Mersenne Twister by the polar method.
// Unlike std::normal_distribution, whose algorithm is left to the standard
// library, the sequence is the same on every platform, so results that
// depend on it are too.
struct NormalStream
{
	std::mt19937 rng;
	bool has_spare = false;
	double spare = 0;

	explicit NormalStream(unsigned int seed) : rng(seed) {}

	double operator()()
	{
		if (has_spare) { has_spare = false; return spare; }
		double u, v, r2;
		do
		{
			u = 2.0 * (((double) rng() + 0.5) / 4294967296.0) - 1.0;
			v = 2.0 * (((double) rng() + 0.5) / 4294967296.0) - 1.0;
			r2 = u * u + v * v;
		} while (r2 >= 1.0 || r2 == 0.0);
		double f = std::sqrt(-2.0 * std::log(r2) / r2);
		spare = v * f;
		has_spare = true;
		return u * f;
	}
};

// N points drawn from the product of the axis densities as a Latin
// hypercube: each density is cut into N slices of equal probability, used
// once each, in an order shuffled by a Mersenne Twister seeded with `seed`
// (a Fisher–Yates shuffle of its own, so that the points do not depend on
// the standard library). This integrates the part of an integrand that is
// additive over the axes without sampling error.
inline std::vector<Eigen::VectorXd> axis_latin_hypercube(const std::vector<AxisDensity> &axes, intptr_t N,
                                                         unsigned int seed)
{
	const intptr_t d = (intptr_t) axes.size();
	std::vector<Eigen::VectorXd> zs((size_t) N, Eigen::VectorXd::Zero(d));
	std::mt19937 rng(seed);
	std::vector<intptr_t> perm((size_t) N);
	for (intptr_t j = 0; j < d; j++)
	{
		std::iota(perm.begin(), perm.end(), 0);
		for (intptr_t i = N - 1; i > 0; i--) std::swap(perm[i], perm[(intptr_t) (rng() % (uint32_t) (i + 1))]);
		for (intptr_t i = 0; i < N; i++) zs[i][j] = axes[j].quantile(((double) perm[i] + 0.5) / (double) N);
	}
	return zs;
}

// Quantile q of a weighted sample (values sorted, weights summing to 1),
// each value standing at the middle of its own weight and the logarithm of
// the quantile interpolated linearly in between.
inline double weighted_log_quantile(const std::vector<std::pair<double, double>> &sorted, double q)
{
	if (sorted.empty()) return 0.0;
	double acc = 0, prev_mid = 0;
	for (size_t i = 0; i < sorted.size(); i++)
	{
		double mid = acc + 0.5 * sorted[i].second;
		if (mid >= q)
		{
			if (i == 0) return sorted[0].first;
			double t = (mid > prev_mid) ? (q - prev_mid) / (mid - prev_mid) : 1.0;
			return std::exp(std::log(sorted[i - 1].first) + t * (std::log(sorted[i].first) - std::log(sorted[i - 1].first)));
		}
		acc += sorted[i].second;
		prev_mid = mid;
	}
	return sorted.back().first;
}

// The same on a working scale: values sorted on that scale, the quantile
// interpolated linearly on it (weighted_log_quantile is this on the log
// scale).
inline double weighted_quantile(const std::vector<std::pair<double, double>> &sorted, double q)
{
	if (sorted.empty()) return 0.0;
	double acc = 0, prev_mid = 0;
	for (size_t i = 0; i < sorted.size(); i++)
	{
		double mid = acc + 0.5 * sorted[i].second;
		if (mid >= q)
		{
			if (i == 0) return sorted[0].first;
			double t = (mid > prev_mid) ? (q - prev_mid) / (mid - prev_mid) : 1.0;
			return sorted[i - 1].first + t * (sorted[i].first - sorted[i - 1].first);
		}
		acc += sorted[i].second;
		prev_mid = mid;
	}
	return sorted.back().first;
}

// Log density of the d-dimensional Student t with `df` degrees of freedom,
// centred at 0 with scale matrix scale² I.
inline double mvt_log_density(const Eigen::VectorXd &z, double df, double scale)
{
	const double d = (double) z.size();
	return std::lgamma(0.5 * (df + d)) - std::lgamma(0.5 * df) - 0.5 * d * std::log(df * M_PI) - d * std::log(scale)
	       - 0.5 * (df + d) * std::log1p(z.squaredNorm() / (df * scale * scale));
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_HYPER_RULE_HPP
