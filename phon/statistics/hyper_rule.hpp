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
#include <phon/statistics/log_gamma.hpp>
#include <phon/statistics/model.hpp>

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

// The effective sample size of the weighted draws of a posterior (the
// candidates of the correction of Bayesian GAMs, the draws of Bayesian
// binomial and Poisson models without random effects) below which their
// estimates are not reliable: the fit then carries a warning. Below the second
// value a handful of draws makes the sums, and the draws are not used at all.
// See hyper_integrate in regression.cpp and bayesian_adjust in bayesian.cpp for
// the comparisons with Stan (2026-12-22).
constexpr double RELIABLE_DRAWS_ESS = 1000.0;
constexpr double USABLE_DRAWS_ESS = 10.0;

// Quantiles and P(x > 0) of a posterior from weighted draws, by control
// variates (fix batch 26, audit A5b-F7 and F11): draws x_t whose weights are W
// under the posterior and U under a reference distribution whose quantiles
// and P(x ≤ 0) are known (ref_q, ref_cdf0); the estimate of a quantile is that
// of the reference plus the difference between the weighted quantiles of the
// same draws under W and under U, and so for P(x ≤ 0). The two share their
// draws, so the difference is far less noisy than either, and it vanishes
// where the posterior is the reference. `probs` increasing; quantiles that
// come out in another order are replaced by those of the draws under W. With
// U empty, those of the draws under W (ref_q and ref_cdf0 are not used).
struct DrawSummary
{
	std::vector<double> q;   // at probs
	double p_positive = 0;   // P(x > 0)
};

inline DrawSummary control_variate_summary(const Eigen::Ref<const Eigen::VectorXd> &x, const Eigen::VectorXd &W,
                                           const Eigen::VectorXd &U, const std::vector<double> &probs,
                                           const std::vector<double> &ref_q, double ref_cdf0)
{
	const intptr_t T = x.size();
	auto summarise = [&](const Eigen::VectorXd &w, std::vector<double> &q, double &cdf0) {
		std::vector<std::pair<double, double>> xs((size_t) T);
		double total = 0;
		for (intptr_t t = 0; t < T; t++) total += w[t];
		for (intptr_t t = 0; t < T; t++) xs[(size_t) t] = {x[t], w[t] / total};
		std::sort(xs.begin(), xs.end());
		q.resize(probs.size());
		for (size_t a = 0; a < probs.size(); a++) q[a] = weighted_quantile(xs, probs[a]);
		cdf0 = 0;
		for (auto &e : xs)
		{
			if (e.first > 0.0) break;
			cdf0 += e.second;
		}
	};
	std::vector<double> qw, qu;
	double fw = 0, fu = 0;
	summarise(W, qw, fw);
	DrawSummary out;
	if (U.size() != T)
	{
		// No reference: the weighted draws alone.
		out.q = qw;
		out.p_positive = std::clamp(1.0 - fw, 0.0, 1.0);
		return out;
	}
	summarise(U, qu, fu);
	out.q.resize(probs.size());
	bool ordered = true;
	for (size_t a = 0; a < probs.size(); a++)
	{
		out.q[a] = ref_q[a] + qw[a] - qu[a];
		if (!std::isfinite(out.q[a]) || (a > 0 && out.q[a] < out.q[a - 1])) ordered = false;
	}
	if (!ordered) out.q = qw;
	out.p_positive = std::clamp(1.0 - (ref_cdf0 + fw - fu), 0.0, 1.0);
	return out;
}

// A sample of about K of T items without replacement, item t being kept with
// probability min(1, c·size[t]), c such that the probabilities sum to K; a kept
// item stands for 1 / probability items (Fearnhead & Clifford 2003, threshold
// resampling). Systematic: one uniform number u in [0, 1) for the whole
// sample, so that neighbors (draws of the same component) are spread evenly.
// Everything is kept, with a multiplicity of 1, when T ≤ K.
struct ThresholdSample
{
	std::vector<intptr_t> item;
	std::vector<double> multiplicity;
};

inline ThresholdSample threshold_sample(const Eigen::VectorXd &size, intptr_t K, double u)
{
	const intptr_t T = size.size();
	ThresholdSample out;
	double c = 0;
	if (T > K)
	{
		// The items kept for certain are the largest ones: c = (K − m) / (sum
		// of the others), for the smallest number m of them that leaves
		// every other probability at most 1.
		std::vector<double> s(size.data(), size.data() + T);
		std::sort(s.begin(), s.end(), std::greater<double>());
		std::vector<double> tail((size_t) T + 1, 0.0);
		for (intptr_t t = T - 1; t >= 0; t--) tail[(size_t) t] = tail[(size_t) t + 1] + s[(size_t) t];
		for (intptr_t m = 0; m < K; m++)
		{
			if (!(tail[(size_t) m] > 0)) break;
			c = (double) (K - m) / tail[(size_t) m];
			if (c * s[(size_t) m] <= 1.0) break;
		}
	}
	double acc = u;
	for (intptr_t t = 0; t < T; t++)
	{
		const double pr = T > K ? std::min(1.0, c * size[t]) : 1.0;
		const double before = std::floor(acc);
		acc += pr;
		if (pr >= 1.0 || std::floor(acc) > before)
		{
			out.item.push_back(t);
			out.multiplicity.push_back(1.0 / pr);
		}
	}
	return out;
}

// The draws that a model keeps for the shape of its posterior (ShapeDraws):
// a threshold sample of `draws` (a row each), whose weights are W under the
// posterior and U under the normal distribution or the mixture that is the
// reference, standardized by the mean and the SDs of the coefficient table.
// Each draw is kept with a probability proportional to the larger of its two
// weights, so that neither of the two distributions rests on a few draws with a
// large weight. The number of draws was chosen for GAMs (see the end of
// hyper_integrate in regression.cpp): SHAPE_DRAWS at most; SHAPE_VALUES bounds
// the size of a model with up to 500 coefficients (4 MB in memory, 5.3 MB in a
// file); beyond, MIN_SHAPE_DRAWS. `u` is the uniform number of threshold_sample.
constexpr intptr_t SHAPE_DRAWS = 8000, MIN_SHAPE_DRAWS = 2000, SHAPE_VALUES = 1000000;

inline ShapeDraws make_shape_draws(const Eigen::MatrixXd &draws, const Eigen::VectorXd &W, const Eigen::VectorXd &U,
                                   const Eigen::VectorXd &mean, const Eigen::MatrixXd &var, double u)
{
	const intptr_t p = draws.cols();
	const intptr_t K = std::clamp(SHAPE_VALUES / p, MIN_SHAPE_DRAWS, SHAPE_DRAWS);
	const ThresholdSample kept = threshold_sample(W.cwiseMax(U), K, u);
	ShapeDraws d;
	d.count = (intptr_t) kept.item.size();
	d.z.reserve((size_t) (d.count * p));
	d.weight.reserve((size_t) d.count);
	d.base_weight.reserve((size_t) d.count);
	for (size_t i = 0; i < kept.item.size(); i++)
	{
		d.weight.push_back((float) (W[kept.item[i]] * kept.multiplicity[i]));
		d.base_weight.push_back((float) (U[kept.item[i]] * kept.multiplicity[i]));
	}
	for (intptr_t j = 0; j < p; j++)
	{
		const double sd = std::sqrt(std::max(var(j, j), 0.0));
		for (intptr_t t : kept.item) d.z.push_back(sd > 0 ? (float) ((draws(t, j) - mean[j]) / sd) : 0.0f);
	}
	return d;
}

// Log density of the d-dimensional Student t with `df` degrees of freedom,
// centred at 0 with scale matrix scale² I.
inline double mvt_log_density(const Eigen::VectorXd &z, double df, double scale)
{
	const double d = (double) z.size();
	return log_gamma(0.5 * (df + d)) - log_gamma(0.5 * df) - 0.5 * d * std::log(df * M_PI) - d * std::log(scale)
	       - 0.5 * (df + d) * std::log1p(z.squaredNorm() / (df * scale * scale));
}

// A seed from two others (the finalizer of MurmurHash3, which spreads
// neighbouring numbers).
inline std::uint32_t mix_seeds(std::uint32_t a, std::uint32_t b)
{
	std::uint32_t h = a * 2654435769u + b;
	h = (h ^ (h >> 16)) * 2246822507u;
	h = (h ^ (h >> 13)) * 3266489909u;
	return h ^ (h >> 16);
}

// A mixture of d-dimensional Student t kernels with a common scale matrix,
// Σ_k c_k t_df(z; z_k, h² S): the proposal of the second stage of the rule of
// Bayesian GAMs (hyper_integrate in regression.cpp), whose centers z_k are
// the points of the first stage, c_k their weights and S their weighted
// covariance. A density estimate of the posterior with heavier tails than
// its own, in every direction: it has mass wherever a weighted point stands,
// in the proportion of that weight, whatever the shape of the region.
struct KernelMixture
{
	Eigen::MatrixXd centers;     // d × K, in the coordinates of the kernel: L⁻¹ z_k
	std::vector<double> prob;    // c_k, summing to 1
	Eigen::MatrixXd L, L_inv;    // h² S = L L'
	int df = 5;
	double norm = 0;             // the density of one kernel at its center

	// Directions in which the weighted points have next to no spread (a few
	// points carry all the weight) keep a kernel of this variance before the
	// bandwidth, in the standardized coordinates of the rule, where the
	// Gaussian approximation at the mode has variance 1.
	static constexpr double MIN_VARIANCE = 0.01;

	// False if fewer than two points have a weight or the covariance is not
	// finite. Weights need not be normalized; those that are not positive are
	// left out.
	bool build(const std::vector<Eigen::VectorXd> &z, const std::vector<double> &w, double bandwidth, int df_)
	{
		const intptr_t n = (intptr_t) z.size();
		if (n == 0) return false;
		const intptr_t d = z[0].size();
		double total = 0;
		intptr_t K = 0;
		for (intptr_t k = 0; k < n; k++) if (w[(size_t) k] > 0) { total += w[(size_t) k]; K++; }
		if (K < 2 || !(total > 0) || !std::isfinite(total)) return false;
		Eigen::VectorXd mean = Eigen::VectorXd::Zero(d);
		for (intptr_t k = 0; k < n; k++) if (w[(size_t) k] > 0) mean += (w[(size_t) k] / total) * z[(size_t) k];
		Eigen::MatrixXd S = Eigen::MatrixXd::Zero(d, d);
		for (intptr_t k = 0; k < n; k++)
		{
			if (!(w[(size_t) k] > 0)) continue;
			const Eigen::VectorXd e = z[(size_t) k] - mean;
			S += (w[(size_t) k] / total) * e * e.transpose();
		}
		if (!S.allFinite()) return false;
		Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(0.5 * (S + S.transpose()));
		if (es.info() != Eigen::Success) return false;
		const Eigen::VectorXd sd = (es.eigenvalues().cwiseMax(MIN_VARIANCE).cwiseSqrt() * bandwidth).eval();
		L = es.eigenvectors() * sd.asDiagonal();
		L_inv = sd.cwiseInverse().asDiagonal() * es.eigenvectors().transpose();
		df = df_;
		const double dd = (double) d, nu = (double) df;
		norm = std::exp(log_gamma(0.5 * (nu + dd)) - log_gamma(0.5 * nu) - 0.5 * dd * std::log(nu * M_PI) - sd.array().log().sum());
		centers.resize(d, K);
		prob.clear();
		prob.reserve((size_t) K);
		for (intptr_t k = 0, c = 0; k < n; k++)
		{
			if (!(w[(size_t) k] > 0)) continue;
			centers.col(c++) = L_inv * z[(size_t) k];
			prob.push_back(w[(size_t) k] / total);
		}
		return std::isfinite(norm) && norm > 0;
	}

	// Rounds each c_k to a power of 4 (before they are normalized again). The
	// mixture is as good a proposal, and the numbers of draws of the kernels
	// (draw_by_kernel) no longer follow the last digits of the weights.
	void round_probabilities()
	{
		double total = 0;
		for (double &c : prob) total += c = std::exp2(2.0 * std::round(0.5 * std::log2(c)));
		for (double &c : prob) c /= total;
	}

	// The density at z. A kernel is norm · (1 + r²/df)^(−(df + d)/2): the
	// power is taken from one square root, by multiplications (df is whole),
	// since this is evaluated for every pair of a point and a center.
	double density(const Eigen::VectorXd &z) const
	{
		const Eigen::VectorXd a = L_inv * z;
		const intptr_t K = centers.cols();
		const int twice = df + (int) centers.rows();   // twice the exponent
		const double inv_df = 1.0 / (double) df;
		double sum = 0;
		for (intptr_t k = 0; k < K; k++)
		{
			const double s = 1.0 / std::sqrt(1.0 + (centers.col(k) - a).squaredNorm() * inv_df);
			double v = 1.0, b = s;
			for (int e = twice; e > 0; e >>= 1, b *= b) if (e & 1) v *= b;
			sum += prob[(size_t) k] * v;
		}
		return norm * sum;
	}

	// M points: the centers by systematic sampling on their probabilities (one
	// uniform number, so that a center of probability c has ⌊Mc⌋ or ⌈Mc⌉
	// points), the deviates of the t from `normal` (a normal vector over the
	// root of a chi-square with df degrees of freedom over df).
	std::vector<Eigen::VectorXd> draw(intptr_t M, NormalStream &normal) const
	{
		const intptr_t d = centers.rows(), K = centers.cols();
		std::vector<Eigen::VectorXd> out;
		out.reserve((size_t) M);
		const double u0 = ((double) normal.rng() + 0.5) / 4294967296.0;
		double acc = prob[0];
		intptr_t k = 0;
		Eigen::VectorXd g(d);
		for (intptr_t i = 0; i < M; i++)
		{
			const double u = ((double) i + u0) / (double) M;
			while (acc < u && k < K - 1) acc += prob[(size_t) ++k];
			for (intptr_t c = 0; c < d; c++) g[c] = normal();
			double chi2 = 0;
			for (int c = 0; c < df; c++) { const double e = normal(); chi2 += e * e; }
			out.push_back(L * (centers.col(k) + g / std::sqrt(chi2 / (double) df)));
		}
		return out;
	}

	// About M draws, ⌊M c_k + u_k⌋ from the k-th kernel, where u_k is uniform
	// (M c_k on average). The random numbers of a kernel depend on `seed` and on
	// its own number, id[k], alone, and `drawn_id` gets the numbers of the draws.
	// In draw(), a rounding difference of the weights can give a draw to the
	// next kernel wherever the cumulated weights cross the grid, and all the
	// draws share one stream; here, after round_probabilities(), the same model
	// in other units or with another origin gives the same points, unless a
	// weight is at the limit between two powers.
	std::vector<Eigen::VectorXd> draw_by_kernel(intptr_t M, std::uint32_t seed, const std::vector<std::uint32_t> &id,
	                                            std::vector<std::uint32_t> &drawn_id) const
	{
		const intptr_t d = centers.rows(), K = centers.cols();
		std::vector<Eigen::VectorXd> out;
		out.reserve((size_t) (M + K));
		drawn_id.clear();
		Eigen::VectorXd g(d);
		for (intptr_t k = 0; k < K; k++)
		{
			const std::uint32_t own = mix_seeds(seed, id[(size_t) k]);
			NormalStream normal(own);
			const double u = ((double) normal.rng() + 0.5) / 4294967296.0;
			const intptr_t count = (intptr_t) std::floor((double) M * prob[(size_t) k] + u);
			for (intptr_t i = 0; i < count; i++)
			{
				for (intptr_t c = 0; c < d; c++) g[c] = normal();
				double chi2 = 0;
				for (int c = 0; c < df; c++) { const double e = normal(); chi2 += e * e; }
				out.push_back(L * (centers.col(k) + g / std::sqrt(chi2 / (double) df)));
				drawn_id.push_back(mix_seeds(own, (std::uint32_t) i));
			}
		}
		return out;
	}
};

// Half the distance between the quantiles of a weighted sample at p ± s, s the
// standard error of the distribution function at the quantile of p (points
// drawn independently): the standard error of that quantile. `sorted`:
// (value, normalized weight) by increasing value.
inline double weighted_quantile_error(const std::vector<std::pair<double, double>> &sorted, double p)
{
	double acc = 0, below = 0, above = 0;
	for (const auto &e : sorted)
	{
		acc += e.second;
		(acc <= p ? below : above) += e.second * e.second;
	}
	const double s = std::sqrt((1.0 - p) * (1.0 - p) * below + p * p * above);
	return 0.5 * std::abs(weighted_quantile(sorted, std::min(p + s, 1.0)) - weighted_quantile(sorted, std::max(p - s, 0.0)));
}

// The Gauss–Hermite rule with m nodes for the standard normal density (the
// probabilists' rule): nodes x and logs of the weights, ∫ f(x) φ(x) dx ≈
// Σ_k w_k f(x_k), exact for polynomials of degree 2m − 1. For rules of any
// size (the "quadrature" option of frequentist mixed models, up to 101 nodes).
//
// The nodes are the eigenvalues of the Jacobi matrix (Golub & Welsch 1969),
// made symmetric and polished by Newton's method on the orthonormal Hermite
// polynomial p_m (p_0 = 1, p_1 = x, √(j + 1) p_{j+1} = x p_j − √j p_{j−1};
// p_m′ = √m p_{m−1}). The weights are the Christoffel numbers
// w_k = 1 / Σ_{j<m} p_j(x_k)², from the same recurrence. Golub and Welsch take
// them from the first components of the eigenvectors, squared: these lose
// their relative accuracy as the weights of the outer nodes shrink (with
// Eigen's solver, an error of 9e-10 for 21 nodes, 1e-5 for 31, 5 % for 41 and
// orders of magnitude beyond; gauss_hermite_prob in mixed_model.cpp, kept for
// its rules of 15 nodes or fewer). An adaptive rule multiplies each weight by
// exp(x_k²/2), so that the outer nodes count as much as the others. Checked
// against rules with 2 to 203 nodes computed with mpmath (50 digits): nodes
// within 2e-16, weights within 6e-14 of their value
// (tools/test_family_numerics.cpp, gen_reference_gauss_hermite.py).
inline void gauss_hermite_rule(int m, std::vector<double> &x, std::vector<double> &log_w)
{
	x.assign((size_t) m, 0.0);
	log_w.assign((size_t) m, 0.0);
	if (m < 2) return;   // one node at 0 with weight 1
	Eigen::MatrixXd J = Eigen::MatrixXd::Zero(m, m);
	for (int k = 1; k < m; k++) J(k, k - 1) = J(k - 1, k) = std::sqrt((double) k);
	const Eigen::VectorXd ev = Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd>(J, Eigen::EigenvaluesOnly).eigenvalues();
	// p_{m−1}(t), p_m(t) and Σ_{j<m} p_j(t)².
	auto hermite = [m](double t, double &last, double &next, double &sum_sq) {
		double p0 = 1.0, p1 = t;
		sum_sq = 1.0;
		for (int j = 1; j < m; j++)
		{
			sum_sq += p1 * p1;
			const double p2 = (t * p1 - std::sqrt((double) j) * p0) / std::sqrt((double) (j + 1));
			p0 = p1;
			p1 = p2;
		}
		last = p0;
		next = p1;
	};
	for (int k = 0; k < m; k++)
	{
		double t = (2 * k + 1 == m) ? 0.0 : 0.5 * (ev[k] - ev[m - 1 - k]);
		double last, next, sum_sq;
		for (int it = 0; it < 3 && t != 0.0; it++)
		{
			hermite(t, last, next, sum_sq);
			const double step = next / (std::sqrt((double) m) * last);
			if (!std::isfinite(step)) break;
			t -= step;
		}
		hermite(t, last, next, sum_sq);
		x[(size_t) k] = t;
		log_w[(size_t) k] = -std::log(sum_sq);
	}
	// Symmetric to the last bit: the nodes and weights of the upper half.
	for (int k = 0; k < m / 2; k++)
	{
		x[(size_t) k] = -x[(size_t) (m - 1 - k)];
		log_w[(size_t) k] = log_w[(size_t) (m - 1 - k)];
	}
}

// A proposal that takes the shape of a weighted sample in many dimensions
// (the adaptive rule of Bayesian mixed models, inla_hyper_rule): a
// multivariate Student t in coordinates of its own, each of which is bent by
// an increasing function so that it has the marginal distribution of the
// sample,
//
//   x_j = g_j(z_j),   z ~ t_df(m, L L').
//
// The posterior of the hyperparameters of a large covariance matrix is close
// to a product of such marginals: their correlations are low (0.3 at most
// with 9 correlated effects of 16 subjects), but the log of an SD that the
// data do not tell apart from 0 has a long left tail (a skewness of −2 to
// −3). An elliptical proposal wastes nearly all its draws on a few such
// coordinates, and a mixture of kernels has too few kernels in 50 dimensions.
//
// g_j is piecewise linear through the quantiles of the sample at the normal
// scores KNOTS, and its slope goes on growing (or stays the same) for OUTER
// steps of STEP beyond them, as it did between the last two segments.
struct ShapedProposal
{
	static constexpr int INNER = 5, OUTER = 4, NODES = INNER + 2 * OUTER;
	static constexpr double STEP = 0.8;

	static double knot(int i) { return STEP * (double) (i - NODES / 2); }

	intptr_t d = 0;
	double df = 20;
	Eigen::MatrixXd at, slope;      // d × NODES: g_j at the knots; d × (NODES − 1): its slopes
	Eigen::VectorXd m;
	Eigen::MatrixXd L, L_inv;
	double log_norm = 0;

	bool finish()
	{
		if (!at.allFinite() || !slope.allFinite() || !m.allFinite() || !(slope.minCoeff() > 0)) return false;
		if (!L.allFinite() || !(L.diagonal().minCoeff() > 0)) return false;
		L_inv = L.triangularView<Eigen::Lower>().solve(Eigen::MatrixXd::Identity(d, d));
		const double dd = (double) d;
		log_norm = log_gamma(0.5 * (df + dd)) - log_gamma(0.5 * df) - 0.5 * dd * std::log(df * M_PI)
		           - L.diagonal().array().log().sum();
		return L_inv.allFinite() && std::isfinite(log_norm);
	}

	// The multivariate t of a normal approximation: centre and covariance.
	bool from_normal(const Eigen::VectorXd &centre, const Eigen::MatrixXd &cov)
	{
		d = centre.size();
		const Eigen::VectorXd sd = cov.diagonal().cwiseSqrt();
		if (!sd.allFinite() || !(sd.minCoeff() > 0)) return false;
		at.resize(d, NODES);
		slope.resize(d, NODES - 1);
		for (int i = 0; i < NODES; i++) at.col(i) = centre + knot(i) * sd;
		for (int i = 0; i + 1 < NODES; i++) slope.col(i) = sd;
		m = Eigen::VectorXd::Zero(d);
		const Eigen::LLT<Eigen::MatrixXd> llt(sd.cwiseInverse().asDiagonal() * cov * sd.cwiseInverse().asDiagonal());
		if (llt.info() != Eigen::Success) return false;
		L = llt.matrixL();
		return finish();
	}

	// The shape of the points x with weights w (those that are not positive
	// are left out). The correlations are shrunk towards 0 as if 4 d points
	// of independent coordinates were added to those of the sample, by its
	// effective size. `each(n, f)` calls f(i) for i in [0, n), on several
	// threads if it can; the result does not depend on their number.
	template<class Each>
	bool from_sample(const std::vector<Eigen::VectorXd> &x, const std::vector<double> &w, Each &&each)
	{
		std::vector<size_t> use;
		double total = 0, squares = 0;
		for (size_t k = 0; k < x.size(); k++)
			if (w[k] > 0) { use.push_back(k); total += w[k]; squares += w[k] * w[k]; }
		if (use.size() < 2 || !std::isfinite(total)) return false;
		const double ess = total * total / squares;
		d = x[use[0]].size();
		at.resize(d, NODES);
		slope.resize(d, NODES - 1);
		each(d, [&](intptr_t j) {
			std::vector<std::pair<double, double>> v(use.size());
			for (size_t i = 0; i < use.size(); i++) v[i] = {x[use[i]][j], w[use[i]] / total};
			std::sort(v.begin(), v.end());
			double q[INNER];
			for (int i = 0; i < INNER; i++) q[i] = weighted_quantile(v, 0.5 * std::erfc(-knot(OUTER + i) / M_SQRT2));
			// Two quantiles that all but coincide keep a distance of 2 % of the range.
			const double least = 0.02 * std::max(q[INNER - 1] - q[0], 1e-8);
			for (int i = 0; i + 1 < INNER; i++) slope(j, OUTER + i) = std::max(q[i + 1] - q[i], least) / STEP;
			const int a = OUTER, b = OUTER + INNER - 2;
			const double left = std::max(slope(j, a) - slope(j, a + 1), 0.0) / STEP;
			const double right = std::max(slope(j, b) - slope(j, b - 1), 0.0) / STEP;
			for (int i = 1; i <= OUTER; i++)
			{
				const double far = std::min(STEP * (double) i, 2.5);
				slope(j, a - i) = slope(j, a) + left * far;
				slope(j, b + i) = slope(j, b) + right * far;
			}
			at(j, NODES / 2) = q[INNER / 2];
			for (int i = NODES / 2; i + 1 < NODES; i++) at(j, i + 1) = at(j, i) + STEP * slope(j, i);
			for (int i = NODES / 2; i > 0; i--) at(j, i - 1) = at(j, i) - STEP * slope(j, i - 1);
		});
		if (!at.allFinite() || !slope.allFinite()) return false;
		// Mean and covariance in the coordinates z, limited to the range of the knots.
		Eigen::MatrixXd Z(d, (intptr_t) use.size());
		each((intptr_t) use.size(), [&](intptr_t i) {
			double unused = 0;
			Z.col(i) = back(x[use[(size_t) i]], unused).cwiseMax(-5.0).cwiseMin(5.0);
		});
		Eigen::VectorXd r((intptr_t) use.size());
		for (size_t i = 0; i < use.size(); i++) r[(intptr_t) i] = w[use[i]] / total;
		m = Z * r;
		Z.colwise() -= m;
		Z.array().rowwise() *= r.array().sqrt().transpose();
		Eigen::MatrixXd S = Eigen::MatrixXd::Zero(d, d);
		S.selfadjointView<Eigen::Lower>().rankUpdate(Z);
		S = S.selfadjointView<Eigen::Lower>();
		const double keep = ess / (ess + 4.0 * (double) d);
		const Eigen::VectorXd var = S.diagonal();
		S *= keep;
		S.diagonal() = var.array() + 1e-6;
		const Eigen::LLT<Eigen::MatrixXd> llt(S);
		if (llt.info() != Eigen::Success) return false;
		L = llt.matrixL();
		return finish();
	}

	// z from x, and the log of the product of dz_j/dx_j.
	Eigen::VectorXd back(const Eigen::VectorXd &x, double &log_jacobian) const
	{
		Eigen::VectorXd z(d);
		double product = 1.0;
		log_jacobian = 0;
		for (intptr_t j = 0; j < d; j++)
		{
			int i = 0;
			while (i + 2 < NODES && x[j] > at(j, i + 1)) i++;
			z[j] = knot(i) + (x[j] - at(j, i)) / slope(j, i);
			product *= slope(j, i);
			if (!(product > 1e-200 && product < 1e200)) { log_jacobian -= std::log(product); product = 1.0; }
		}
		log_jacobian -= std::log(product);
		return z;
	}

	double log_density(const Eigen::VectorXd &x) const
	{
		double lj = 0;
		const Eigen::VectorXd e = L_inv.triangularView<Eigen::Lower>() * (back(x, lj) - m);
		return log_norm - 0.5 * (df + (double) d) * std::log1p(e.squaredNorm() / df) + lj;
	}

	Eigen::VectorXd draw(NormalStream &normal) const
	{
		Eigen::VectorXd g(d);
		for (intptr_t c = 0; c < d; c++) g[c] = normal();
		double chi2 = 0;
		for (int c = 0; c < (int) df; c++) { const double e = normal(); chi2 += e * e; }
		const Eigen::VectorXd z = m + (L.triangularView<Eigen::Lower>() * g) / std::sqrt(chi2 / df);
		Eigen::VectorXd x(d);
		for (intptr_t j = 0; j < d; j++)
		{
			const int i = std::clamp((int) std::floor(z[j] / STEP) + NODES / 2, 0, NODES - 2);
			x[j] = at(j, i) + (z[j] - knot(i)) * slope(j, i);
		}
		return x;
	}
};

} // namespace phonometrica::stats

#endif // PHONOMETRICA_HYPER_RULE_HPP
