// Phonometrica — PSIS-LOO (Pareto Smoothed Importance Sampling Leave-One-Out cross-validation).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Algorithm reference (published mathematical specifications):
//   Vehtari, A., Gelman, A. & Gabry, J. (2017). Practical Bayesian model evaluation using leave-one-out
//     cross-validation and WAIC. Statistics and Computing 27(5), 1413-1432.
//   Vehtari, A., Simpson, D., Gelman, A., Yao, Y. & Gabry, J. (2024). Pareto smoothed importance sampling. Journal of
//     Machine Learning Research 25(72), 1-58. (the weak prior on k, the threshold min(1 - 1/log10(S), 0.7))
//   Zhang, J. & Stephens, M.A. (2009). A new and efficient estimation method for the generalized Pareto distribution.
//     Technometrics 51(3), 316-325.
//
// Credits: gpdfit, gpd_quantile, psis_tail_length, pareto_k_threshold and the smoothing of the weights in
// compute_loo_from_loglik are adapted from the R package loo, version 2.8.0 (gpdfit, lx, adjust_k_wip, qgpd,
// n_pareto, do_psis_i, psis_smooth_tail, ps_khat_threshold, pointwise_loo_calcs), by Aki Vehtari, Jonah Gabry, Måns
// Magnusson, Yuling Yao, Paul-Christian Bürkner, Topi Paananen and Andrew Gelman (Copyright (C) the authors;
// https://CRAN.R-project.org/package=loo). loo is distributed under the GNU General Public License, version 3 or later
// ("GPL (>= 3)"), and those portions are included here under the same terms. Validated against loo 2.8.0.
//
// Note: The core architecture and integration logic were designed and authored by Julien Eychenne. The statistical
// estimation logic in this file was developed with the assistance of Claude Opus 4.6 and later (Anthropic), based on
// published statistical literature and reference R implementations. All AI-assisted logic has been manually audited,
// refactored, and validated against a diverse suite of datasets and reference R packages to ensure mathematical
// accuracy and implementation integrity. While every effort has been made to ensure reliability, this software is
// provided without a guarantee of being bug-free. In the event that discrepancies or errors are discovered, the author
// will do his best to address them.

#ifndef PHONOMETRICA_PSIS_HPP
#define PHONOMETRICA_PSIS_HPP

#include <cmath>
#include <vector>
#include <algorithm>
#include <limits>
#include <numeric>
#include <utility>
#include <Eigen/Dense>
#include <phon/statistics/model.hpp>
#include <phon/statistics/parallel.hpp>

namespace phonometrica::stats {


// =====================================================================
// Generalized Pareto distribution
// =====================================================================
//
// Shape k and scale sigma of the generalized Pareto distribution
//
//   F(z) = 1 - (1 + k z / sigma)^(-1/k)
//
// from M exceedances over a threshold, sorted in ascending order, by the
// empirical Bayes estimator of Zhang & Stephens (2009). The shape is then
// shrunk towards 0.5 with the weight of 10 observations, loo's weakly
// informative prior, which steadies it when the tail is short. Unlike the
// estimators based on moments or L-moments, this one exists for k >= 1.
// k is infinite when it cannot be computed, for example when more than a
// quarter of the exceedances are zero because the largest one exceeds them
// by more than the range of a double.
//
// Adapted from gpdfit, lx and adjust_k_wip of the R package loo, version
// 2.8.0 (GNU GPL version 3 or later; see the header).
inline std::pair<double, double> gpdfit(const double *x, intptr_t M)
{
	const double inf = std::numeric_limits<double>::infinity();
	constexpr double PRIOR = 3;
	const double x_max = x[M - 1];
	const double x_star = x[(intptr_t) std::floor(M / 4.0 + 0.5) - 1];   // the first quartile
	if (!(x_star > 0) || !std::isfinite(x_max)) return {inf, inf};

	const intptr_t grid = 30 + (intptr_t) std::floor(std::sqrt((double) M));
	std::vector<double> theta(grid), l_theta(grid);
	const Eigen::Map<const Eigen::ArrayXd> xs(x, M);
	double l_max = -inf;
	for (intptr_t j = 0; j < grid; j++)
	{
		theta[j] = 1.0 / x_max + (1.0 - std::sqrt((double) grid / (j + 0.5))) / PRIOR / x_star;
		// The profile log-likelihood at theta.
		const double a = -theta[j];
		const double k = (a * xs).log1p().sum() / (double) M;
		l_theta[j] = (double) M * (std::log(a / k) - k - 1.0);
		if (std::isnan(l_theta[j])) return {inf, inf};
		l_max = std::max(l_max, l_theta[j]);
	}

	// The mean of theta, weighted by that likelihood.
	double sum_w = 0, theta_hat = 0;
	for (intptr_t j = 0; j < grid; j++)
	{
		const double w = std::exp(l_theta[j] - l_max);
		sum_w += w;
		theta_hat += w * theta[j];
	}
	theta_hat /= sum_w;

	double k = (-theta_hat * xs).log1p().sum() / (double) M;
	const double sigma = -k / theta_hat;
	constexpr double PRIOR_N = 10, PRIOR_K = 0.5;
	k = (k * (double) M + PRIOR_N * PRIOR_K) / ((double) M + PRIOR_N);
	if (std::isnan(k)) return {inf, inf};
	return {k, sigma};
}

// The quantile function (adapted from qgpd of loo).
inline double gpd_quantile(double p, double k, double sigma)
{
	if (k == 0) return -sigma * std::log1p(-p);
	return sigma * std::expm1(-k * std::log1p(-p)) / k;
}

// Number of weights in the tail that is smoothed, for S independent draws
// (adapted from n_pareto of loo).
inline intptr_t psis_tail_length(intptr_t S)
{
	return (intptr_t) std::ceil(std::min(0.2 * (double) S, 3.0 * std::sqrt((double) S)));
}

// The value of k above which the estimate from S draws is not reliable
// (adapted from ps_khat_threshold of loo): 0.67 for 1000 draws.
inline double pareto_k_threshold(intptr_t S)
{
	return std::min(1.0 - 1.0 / std::log10((double) S), 0.7);
}


// =====================================================================
// The mean of importance ratios
// =====================================================================
//
// log((1/N) Σ_k v_k), v_k = exp(log_v[k]), the importance-sampling estimate
// of an integral ∫ f = E_q[f/q] from N points drawn from q; a point that
// failed, or fell where f is 0, is a v_k of 0 (log_v −∞, or left out of
// log_v: log_v.size() ≤ N, the missing ones count as 0). Also:
//   • se: its Monte Carlo standard error on the log scale (delta method,
//     the points taken as independent: an upper bound for a Latin
//     hypercube);
//   • ess: the effective sample size of the ratios, (Σ v)² / Σ v²;
//   • k: the Pareto k of the ratios, the shape of the generalized Pareto
//     distribution fitted to the largest of them (as in compute_loo_from_loglik,
//     with gpdfit), for diagnostics.
// se is +∞ (unknown) when the effective sample size is below 5 % of N, a
// handful of ratios making the sum, or when fewer than two ratios are
// positive. Measured over 50 seeds
// of the sampling rule of Gaussian mixed models (fix batch 24), against
// quadrature: in ordinary cases (three and four hyperparameters) se is
// never unknown and 0 to 2 errors of 50 exceed 2 se; on a near-singular
// random slope, whose errors reach 0.4, it is unknown for 2 seeds, and on
// the others it is large where the error is (up to 0.15), with 8 errors of
// 48 beyond 2 se: where the sampling misses the heavy part of the
// posterior, no statistic of the sample can see it. The rule of loo (k above
// pareto_k_threshold(N): the estimate is not reliable) was tried first: it
// called the error unknown for 35 of the 50 seeds of the hard case (errors
// of the others up to 0.1), but also for most Gaussian GAMs with 256 points
// and for three of four ordinary random slopes, whose errors are below 0.02:
// in these samplers the ratios are bounded (the heavy-tailed component of
// the proposal, or the axis densities, decay more slowly than the target),
// and a few that are two or three times the others are enough to raise k,
// up to 1.04 for an uncorrelated random slope whose error was 0.006.
// Used for the log marginal likelihood of Bayesian models (fix batch 24).
struct ImportanceMean
{
	double log_mean = std::numeric_limits<double>::quiet_NaN();
	double se = std::numeric_limits<double>::quiet_NaN();
	double k = std::numeric_limits<double>::quiet_NaN();
	double ess = std::numeric_limits<double>::quiet_NaN();
};

inline ImportanceMean importance_log_mean(const std::vector<double> &log_v, intptr_t N)
{
	const double inf = std::numeric_limits<double>::infinity();
	ImportanceMean out;
	if (N < 1 || (intptr_t) log_v.size() > N) return out;
	double mx = -inf;
	intptr_t positive = 0;
	for (double v : log_v)
	{
		if (std::isnan(v)) continue;
		mx = std::max(mx, v);
		if (v > -inf) positive++;
	}
	if (!std::isfinite(mx)) return out;
	// Sums of v / max and of its square.
	double s1 = 0, s2 = 0;
	std::vector<double> r((size_t) N, 0.0);
	for (size_t i = 0; i < log_v.size(); i++)
	{
		const double v = std::isnan(log_v[i]) ? 0.0 : std::exp(log_v[i] - mx);
		r[i] = v;
		s1 += v;
		s2 += v * v;
	}
	const double Nd = (double) N, mean = s1 / Nd;
	out.log_mean = mx + std::log(mean);
	out.se = inf;
	if (positive < 2 || N < 2) return out;
	const double var = std::max(s2 / Nd - mean * mean, 0.0) * Nd / (Nd - 1.0);
	const double se = std::sqrt(var / Nd) / mean;
	out.ess = s1 * s1 / s2;

	// The Pareto k of the largest ratios.
	const intptr_t M = psis_tail_length(N);
	if (M >= 5 && N > M)
	{
		std::sort(r.begin(), r.end());
		const double cutoff = r[(size_t) (N - M - 1)];
		std::vector<double> exc((size_t) M);
		for (intptr_t j = 0; j < M; j++) exc[(size_t) j] = r[(size_t) (N - M + j)] - cutoff;
		if (exc.back() > 0)
		{
			out.k = gpdfit(exc.data(), M).first;
		}
	}
	if (out.ess < 0.05 * Nd) return out;
	out.se = se;
	return out;
}


// =====================================================================
// PSIS-LOO computation from a pointwise log-likelihood matrix
// =====================================================================
//
// loglik_matrix: n_obs × S row-major matrix, where
//   loglik_matrix[i * S + s] = log p(y_i | theta^(s))
//
// For each observation i, with the draws taken as independent:
//   1. The importance ratios are r_s = 1 / p(y_i | theta^(s)), divided by
//      the largest one.
//   2. The generalized Pareto distribution is fitted to the largest ratios
//      (psis_tail_length): to the ratios themselves, not to their
//      logarithms, whose tail is exponential whatever the shape of the tail
//      of the ratios (audit A6-F2).
//   3. They are replaced by the expected order statistics of the fitted
//      distribution, truncated at the largest raw ratio.
//   4. elpd_loo_i = log(sum_s w_s p(y_i | theta^(s))) with the normalised
//      weights w.
// The tail is left as it is, and k is infinite, when it has fewer than 5
// values, when its values are all the same, or when no shape can be fitted.
//
// log_weight (optional, S values): the draws are not draws of the posterior
// but of another density q, and log_weight[s] is log(posterior / q) at draw
// s, up to a constant (-inf for a draw that does not count). The ratios of
// step 1 are then r_s = exp(log_weight[s]) / p(y_i | theta^(s)), those of
// the posterior without observation i over q, and k is the shape of their
// tail (as loo's loo_approximate_posterior: Magnusson, Andersen, Jonasson &
// Vehtari 2019, section 2.1). Drawing from a normal approximation of the
// posterior and leaving the weights out gives the criterion of that
// approximation, with a low k however far it is from the posterior.
//
// Steps 1 to 4 are adapted from do_psis_i, psis_smooth_tail and
// pointwise_loo_calcs of loo 2.8.0 (GNU GPL version 3 or later; see the
// header).
//
// Populates model.loo_ic, model.p_loo, model.se_loo, model.elpd_loo_i,
// model.pareto_k, model.pareto_k_threshold.

// Steps 2 and 3 on S log ratios lw relative to the largest one (their
// maximum is 0; -inf for a ratio of 0), in place: returns k, infinite when
// the tail is left as it is. order (S values) and exc (M values) are
// scratch buffers.
inline double psis_smooth_tail(std::vector<double> &lw, std::vector<intptr_t> &order, std::vector<double> &exc, intptr_t M)
{
	constexpr intptr_t MIN_TAIL = 5;
	const intptr_t S = (intptr_t) lw.size();
	double pk = std::numeric_limits<double>::infinity();
	if (M < MIN_TAIL || S <= M) return pk;

	// 2. The tail: the M largest, sorted, over the next largest.
	// Only the ratios above a bound are sorted: the bound comes from one
	// ratio in S / 1024, and is such that about twice as many as needed are
	// above it. If there are fewer than M + 1 (never seen), all are.
	auto less = [&](intptr_t a, intptr_t b) { return lw[a] < lw[b]; };
	intptr_t N = 0;   // the candidates: order[0 .. N)
	if (const intptr_t stride = S / 1024; stride >= 4)
	{
		double probe[1024];
		for (intptr_t j = 0; j < 1024; j++) probe[j] = lw[j * stride + j % stride];
		const intptr_t above = std::min<intptr_t>(1023, 2 * M / stride + 8);
		std::nth_element(probe, probe + (1023 - above), probe + 1024);
		const double bound = probe[1023 - above];
		for (intptr_t s = 0; s < S; s++)
		{
			order[N] = s;
			N += lw[s] >= bound;
		}
		if (N == S) N = 0;
	}
	if (N <= M)
	{
		std::iota(order.begin(), order.end(), (intptr_t) 0);
		N = S;
	}
	std::nth_element(order.begin(), order.begin() + (N - M - 1), order.begin() + N, less);
	const double cutoff = std::exp(lw[order[N - M - 1]]);
	const intptr_t *tail = order.data() + (N - M);
	std::sort(order.begin() + (N - M), order.begin() + N, less);
	const double lowest = lw[tail[0]], highest = lw[tail[M - 1]];
	if (std::abs(highest - lowest) >= std::numeric_limits<double>::epsilon() / 100)
	{
		for (intptr_t j = 0; j < M; j++) exc[j] = std::exp(lw[tail[j]]) - cutoff;
		auto [k, sigma] = gpdfit(exc.data(), M);
		// 3. Smoothed, truncated at the largest raw ratio (0 on this scale).
		if (std::isfinite(k) && sigma > 0)
		{
			pk = k;
			for (intptr_t j = 0; j < M; j++)
			{
				const double p = ((double) j + 0.5) / (double) M;
				lw[tail[j]] = std::min(std::log(gpd_quantile(p, k, sigma) + cutoff), 0.0);
			}
		}
	}
	return pk;
}

// The Monte Carlo standard error of LOO-IC. elpd_loo_i is −log Σ_s r_is + log Σ_s w_s,
// with w_s the weights of the draws (or of the points of an integration) and
// r_is = w_s / p(y_i | draw s), so that a draw moves their sum over the
// observations by D_s = Σ_i (w_s / W − r_is / R_i), W and R_i the sums over s. The
// draws are put in COUNT batches, of independent draws (two that go in pairs
// belong to the same one), and the error is that of the sum of the COUNT
// values of D. The errors of the observations are not added up as if they were
// independent, as in mcse_elpd_loo of loo: they come from the same draws, and
// those of a mixed model go together where the draws miss the posterior of the
// SDs and the correlations of the random effects (with 52 such parameters, the
// error was 2 over seeds for elpd_loo, and no observation was off by more
// than 0.5 in most seeds).
struct LooBatches
{
	static constexpr intptr_t COUNT = 32;
	double d[COUNT] = {};

	// Adds an observation: its sums of r by batch, and the sums of w.
	void add(const double *r, const double *w)
	{
		double sr = 0, sw = 0;
		for (intptr_t b = 0; b < COUNT; b++) { sr += r[b]; sw += w[b]; }
		if (!(sr > 0) || !(sw > 0)) return;
		for (intptr_t b = 0; b < COUNT; b++) d[b] += w[b] / sw - r[b] / sr;
	}

	// Takes an observation out again: its value is then computed otherwise (with draws of its own, whose
	// error the caller adds).
	void remove(const double *r, const double *w)
	{
		double sr = 0, sw = 0;
		for (intptr_t b = 0; b < COUNT; b++) { sr += r[b]; sw += w[b]; }
		if (!(sr > 0) || !(sw > 0)) return;
		for (intptr_t b = 0; b < COUNT; b++) d[b] -= w[b] / sw - r[b] / sr;
	}

	// The standard error of LOO-IC = −2 Σ_i elpd_loo_i.
	double error() const
	{
		double mean = 0, squares = 0;
		for (double v : d) mean += v / (double) COUNT;
		for (double v : d) squares += (v - mean) * (v - mean);
		return 2.0 * std::sqrt(squares * (double) COUNT / (double) (COUNT - 1));
	}
};

// LOO-IC, p_loo and their standard error from model.elpd_loo_i and
// model.lppd (0 for p_loo if WAIC has not been computed).
inline void set_loo_totals(Model &model)
{
	const intptr_t n = model.elpd_loo_i.size();
	if (n < 1) return;
	double total_elpd_loo = 0;
	for (intptr_t i = 0; i < n; i++)
		total_elpd_loo += model.elpd_loo_i[i];

	// p_loo = lppd - elpd_loo (effective number of parameters).
	double p_loo_val = std::isnan(model.lppd) ? 0.0 : (model.lppd - total_elpd_loo);

	// SE(LOO-IC) = 2 * sqrt(n * Var_i(elpd_loo_i))
	double mean_elpd = total_elpd_loo / n;
	double var_elpd = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double d = model.elpd_loo_i[i] - mean_elpd;
		var_elpd += d * d;
	}
	var_elpd /= (n - 1);

	model.loo_ic = -2.0 * total_elpd_loo;
	model.p_loo  = p_loo_val;
	model.se_loo = 2.0 * std::sqrt(static_cast<double>(n) * var_elpd);
}

// The sums of the weights of the S draws by batch (LooBatches): COUNT values.
inline void loo_batch_weights(const double *log_weight, intptr_t S, double *batch_w)
{
	constexpr intptr_t B = LooBatches::COUNT;
	const double inf = std::numeric_limits<double>::infinity();
	for (intptr_t b = 0; b < B; b++) batch_w[b] = 0.0;
	double top = log_weight ? -inf : 0.0;
	for (intptr_t s = 0; log_weight && s < S; s++) top = std::max(top, log_weight[s]);
	for (intptr_t s = 0; s < S; s++) batch_w[(s / 2) % B] += log_weight ? std::exp(log_weight[s] - top) : 1.0;
}

// Scratch buffers of loo_row, for S draws and a tail of M of them.
struct LooScratch
{
	std::vector<double> lw, exc;
	std::vector<intptr_t> order;

	LooScratch() = default;
	LooScratch(intptr_t S, intptr_t M) : lw((size_t) S), exc((size_t) M), order((size_t) S) {}
};

// Steps 1 to 4 for one observation, whose log-likelihood at the S draws is `row`: returns elpd_loo_i and sets pk
// to its Pareto k. `sums` (2 · LooBatches::COUNT values, 0 on entry) receives its ratios summed by batch, in two
// halves: draws s, s + 2·COUNT, s + 4·COUNT... go together (see compute_loo_from_loglik, and loo_batch_sums).
// compute_loo_from_loglik calls it for every row of its matrix; a caller that cannot hold the matrix (binomial and
// Poisson models without random effects, bayesian.cpp) computes a few rows at a time.
//
// `numerators`, if given (as many values as `sums`, 0 on entry), receives in the same way the products of the
// smoothed ratios and of p(y_i | draw), whose sum is the numerator of elpd_loo_i = log(Σ_s r_is p_is / Σ_s r_is).
// Without smoothing that product is the weight of the draw, which is what LooBatches::add takes by default; with
// weighted draws the smoothed ratios of the tail are not the raw ones, and in a model whose observations have the
// same tail (the draws with the largest weights) the difference adds up over the observations (bayesian.cpp).
inline double loo_row(const double *row, intptr_t S, intptr_t M, const double *log_weight, LooScratch &scratch, double &pk,
                      Eigen::Ref<Eigen::ArrayXd> sums, double *numerators = nullptr)
{
	const double inf = std::numeric_limits<double>::infinity();
	constexpr intptr_t B = LooBatches::COUNT;
	std::vector<double> &lw = scratch.lw, &exc = scratch.exc;
	std::vector<intptr_t> &order = scratch.order;

	// 1. Log ratios, relative to the largest.
	pk = inf;
	double max_lr = -inf;
	bool impossible = false;
	for (intptr_t s = 0; s < S; s++)
	{
		const double lq = log_weight ? log_weight[s] : 0.0;
		if (lq == -inf) { lw[s] = -inf; continue; }
		// A draw that gives the observation no probability at all.
		if (row[s] == -inf) { impossible = true; break; }
		lw[s] = lq - row[s];
		max_lr = std::max(max_lr, lw[s]);
	}
	if (impossible || !std::isfinite(max_lr)) return -inf;
	for (intptr_t s = 0; s < S; s++) lw[s] -= max_lr;

	// 2 and 3. The tail, smoothed.
	pk = psis_smooth_tail(lw, order, exc, M);

	// 4. elpd_loo_i, from sums on the log scale.
	double max_lw = -inf, max_v = -inf;
	for (intptr_t s = 0; s < S; s++)
	{
		max_lw = std::max(max_lw, lw[s]);
		max_v = std::max(max_v, lw[s] + row[s]);
	}
	double sum_v = 0;
	for (intptr_t s = 0; s < S; s += 2 * B)
	{
		const intptr_t K = std::min(2 * B, S - s);
		const Eigen::Map<const Eigen::ArrayXd> l(lw.data() + s, K), r(row + s, K);
		sums.head(K) += (l - max_lw).exp();
		sum_v += (l + r - max_v).exp().sum();
		if (numerators) Eigen::Map<Eigen::ArrayXd>(numerators, K) += (l + r - max_v).exp();
	}
	return (max_v + std::log(sum_v)) - (max_lw + std::log(sums.sum()));
}

// The sums of loo_row by batch: COUNT values, for LooBatches.
inline void loo_batch_sums(const Eigen::Ref<const Eigen::ArrayXd> &sums, double *r)
{
	for (intptr_t b = 0; b < LooBatches::COUNT; b++) r[b] = sums[2 * b] + sums[2 * b + 1];
}

inline void compute_loo_from_loglik(Model &model, const std::vector<double> &loglik_matrix,
                                     intptr_t n, intptr_t S, const double *log_weight = nullptr, int threads = 1)
{
	const intptr_t M = psis_tail_length(S);
	if (S <= M || n < 1) return;   // leave the LOO fields as NaN

	std::vector<double> elpd_loo(n);
	std::vector<double> pk(n);

	// Scratch buffers (one set per thread, reused across observations).
	std::vector<LooScratch> scratch((size_t) for_each_index_lanes(threads, n), LooScratch(S, M));

	// The draws of each batch, two by two (antithetic draws follow each other).
	LooBatches batches;
	constexpr intptr_t B = LooBatches::COUNT;
	double batch_w[B] = {};
	Eigen::ArrayXXd batch_r(2 * B, n);   // the ratios of each observation, summed by batch (two halves)
	batch_r.setZero();
	loo_batch_weights(log_weight, S, batch_w);

	for_each_index_on(threads, n, [&](int lane, intptr_t i) {
		elpd_loo[i] = loo_row(loglik_matrix.data() + i * S, S, M, log_weight, scratch[(size_t) lane], pk[i], batch_r.col(i));
	});
	for (intptr_t i = 0; i < n; i++)
	{
		double r[B];
		loo_batch_sums(batch_r.col(i), r);
		batches.add(r, batch_w);   // without effect for an observation whose sums are 0
	}

	// Store per-observation values, then the totals.
	model.pareto_k_threshold = pareto_k_threshold(S);
	model.elpd_loo_i.resize(n);
	model.pareto_k.resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		model.elpd_loo_i[i] = elpd_loo[i];
		model.pareto_k[i] = pk[i];
	}
	set_loo_totals(model);
	model.mcse_loo = std::isfinite(model.loo_ic) ? batches.error() : std::numeric_limits<double>::quiet_NaN();
}


} // namespace phonometrica::stats

#endif // PHONOMETRICA_PSIS_HPP
