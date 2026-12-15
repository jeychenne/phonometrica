/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * Portions of this file (the observed randomised PIT residual, after getQuantile with method = "PIT", and the         *
 * dispersion test, after testDispersion and getP) are adapted from the R package DHARMa, version 0.4.7, by Florian    *
 * Hartig (author and maintainer) with contributions by Lukas Lohse and Melina de Souza Leite (Copyright (C) Florian   *
 * Hartig and contributors): Hartig, F. (2024). DHARMa: Residual Diagnostics for Hierarchical (Multi-Level / Mixed)    *
 * Regression Models. R package version 0.4.7. https://CRAN.R-project.org/package=DHARMa. DHARMa is distributed under  *
 * the GNU General Public License, version 3 or later ("GPL (>= 3)"), and those portions are included here under the   *
 * same terms. The definition of outliers and the conventions of the plot against the ranked predictions are DHARMa's. *
 * The AR(1) transform applied to the responses of AR(1) GAMs is adapted from the R package mgcv, version 1.9-3        *
 * (bam.fit, AR.resid; Copyright (C) Simon N. Wood; GNU GPL version 2 or later), as in Model::compute_ar_residuals.    *
 * The binomial test of the outlier count (kept for comparison) is adapted from R's binom.test (R 4.5.0, package       *
 * stats; R Core Team; GNU GPL version 2 or 3). The samplers, the unconditional simulation and the two Monte Carlo     *
 * tests described below (uniformity, outliers) are Phonometrica's own, not DHARMa's.                                  *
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
 * Created: 31/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.6 (Anthropic), based  *
 * on published statistical literature and reference R implementations (including DHARMa, as noted above).             *
 * All AI-assisted logic has been manually audited, refactored, and validated against a diverse suite of datasets and  *
 * reference R packages to ensure mathematical accuracy and implementation integrity.                                  *
 * While every effort has been made to ensure reliability, this software is provided without a guarantee of being      *
 * bug-free. In the event that discrepancies or errors are discovered, the author will do his best to address them.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

// Compiled with -ffp-contract=off (CMakeLists.txt), like sampling.cpp: the simulated values are computed with the same
// rounding on every processor (see sampling.hpp).

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <vector>
#include <boost/math/distributions/binomial.hpp>
#include <Eigen/Dense>
#include <phon/analysis/sampling.hpp>
#include <phon/analysis/scaled_residuals.hpp>

namespace phonometrica::stats {
namespace {

// =====================================================================
// Kolmogorov-Smirnov test against U(0,1), as R's ks.test with the
// asymptotic p-value (kept for comparison: ks_*_classical)
// =====================================================================

static std::pair<double, double> ks_test_uniform(const double *data, intptr_t n)
{
	if (n <= 0) return {0.0, 1.0};

	std::vector<double> sorted(data, data + n);
	std::sort(sorted.begin(), sorted.end());

	double d_plus = 0, d_minus = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double fn      = double(i + 1) / n;
		double fn_prev = double(i)     / n;

		d_plus  = std::max(d_plus,  fn - sorted[i]);
		d_minus = std::max(d_minus, sorted[i] - fn_prev);
	}
	double D = std::max(d_plus, d_minus);

	// Asymptotic p-value via Kolmogorov distribution.
	double lambda = std::sqrt(double(n)) * D;
	double pval = 0;
	for (int k = 1; k <= 200; k++)
	{
		double term = std::exp(-2.0 * k * k * lambda * lambda);
		if (k % 2 == 1)
			pval += term;
		else
			pval -= term;
		if (term < 1e-15) break;
	}
	pval *= 2.0;
	pval = std::clamp(pval, 0.0, 1.0);

	return {D, pval};
}

// =====================================================================
// Dispersion test (DHARMa simulation-based)
// =====================================================================
//
// Adapted from DHARMa::testDispersion(type = "DHARMa", refit = FALSE) and
// getP, DHARMa 0.4.7 (Florian Hartig; GNU GPL version 3 or later; see the
// header):
//   expectedVar <- sd(simulatedResponse)^2
//   spread <- function(x) var(x - fittedPredictedResponse) / expectedVar
//   observed  = spread(observedResponse)
//   simulated = apply(simulatedResponse, 2, spread)
//   p = getP(simulated, observed, alternative = "two.sided")
//
// The test statistic is the variance of the raw residuals (y - fitted) on
// the response scale. The normaliser expectedVar is common to the observed
// and the simulated spreads, so it changes neither their order nor the
// reported ratio: the comparisons below are made on the unnormalised
// variances. When expectedVar is 0, i.e. when every simulated response is
// the same, DHARMa returns p = 1 and a ratio of NaN; this function returns 1
// for both.
//
// The p-value is computed on the empirical distribution of T_k using
// DHARMa's getP() convention for "two.sided":
//   p = min(2 * min(P(T_k >= T_obs), P(T_k <= T_obs)), 1)
// where P is estimated by relative frequency across the m replicates.
//
// T_sim_unnorm[s] = var(y_sim_s - fitted) (divisor n - 1), accumulated by the
// caller block by block; T_obs_unnorm the same for y.
//
// Returns (ratio, p_value) where ratio = T_obs_unnorm / mean_s[T_sim_unnorm]
// (DHARMa reports ratioObsSim likewise).

static std::pair<double, double> dharma_dispersion_test(double T_obs_unnorm, const std::vector<double> &T_sim_unnorm,
                                                         bool degenerate, intptr_t n)
{
	int nsim = (int) T_sim_unnorm.size();
	if (n < 2 || nsim < 2 || degenerate) return {1.0, 1.0};

	double mean_T_sim_unnorm = 0;
	for (int s = 0; s < nsim; s++) mean_T_sim_unnorm += T_sim_unnorm[s];
	mean_T_sim_unnorm /= double(nsim);

	// ── Two-sided empirical p-value (DHARMa getP convention) ─────────
	int count_ge = 0, count_le = 0;
	for (int s = 0; s < nsim; s++) {
		if (T_sim_unnorm[s] >= T_obs_unnorm) count_ge++;
		if (T_sim_unnorm[s] <= T_obs_unnorm) count_le++;
	}
	double p_ge = double(count_ge) / double(nsim);
	double p_le = double(count_le) / double(nsim);
	double pval = std::min(2.0 * std::min(p_ge, p_le), 1.0);

	double ratio = (mean_T_sim_unnorm > 0) ? (T_obs_unnorm / mean_T_sim_unnorm) : 1.0;

	return {ratio, pval};
}

// =====================================================================
// Binomial test of the outlier count (kept for comparison only)
// =====================================================================

// R's binom.test(k, n, p0, alternative = "two.sided"): the sum of the
// probabilities of all counts no more probable than k (relative tolerance
// 1e-7), p0 = 2/(m + 1). Adapted from binom.test of R 4.5.0 (package stats;
// R Core Team; GNU GPL version 2 or 3): its steps for the two-sided p-value
// (the tolerance 1 + 1e-7, the case k equal to the mean, the near and far
// tails); the null probability and the number of trials are DHARMa's
// (testOutliers, type = "binomial").
static double outlier_test_binomial(int k, intptr_t n, int nsim)
{
	if (n <= 0 || nsim <= 0) return 1.0;
	const double p0 = 2.0 / (nsim + 1);
	boost::math::binomial_distribution<double> binom(double(n), p0);
	const double mean = double(n) * p0;
	const double d = boost::math::pdf(binom, double(k)) * (1 + 1e-7);
	if (double(k) == mean) return 1.0;
	double p;
	if (double(k) < mean)
	{
		// Counts above the mean no more probable than k: the pmf decreases from ceil(mean) on, so they form a tail
		// [first, n]; find first by bisection.
		intptr_t lo = (intptr_t) std::ceil(mean), hi = n + 1;
		while (lo < hi) {
			intptr_t mid = lo + (hi - lo) / 2;
			if (boost::math::pdf(binom, double(mid)) <= d) hi = mid; else lo = mid + 1;
		}
		double upper = (lo <= n) ? boost::math::cdf(boost::math::complement(binom, double(lo - 1))) : 0.0;
		p = boost::math::cdf(binom, double(k)) + upper;
	}
	else
	{
		// Counts below the mean no more probable than k: [0, last], the pmf increasing up to floor(mean).
		intptr_t lo = -1, hi = (intptr_t) std::floor(mean);
		while (lo < hi) {
			intptr_t mid = lo + (hi - lo + 1) / 2;
			if (boost::math::pdf(binom, double(mid)) <= d) lo = mid; else hi = mid - 1;
		}
		double lower = (lo >= 0) ? boost::math::cdf(binom, double(lo)) : 0.0;
		p = lower + boost::math::cdf(boost::math::complement(binom, double(k - 1)));
	}
	return std::min(1.0, p);
}


// =====================================================================
// Link (to recover the fixed-effects predictor of a model saved without X)
// =====================================================================

static double link_fn(double mu, const String &family)
{
	if (family == "binomial" || family == "beta") {
		mu = std::clamp(mu, 1e-10, 1.0 - 1e-10);
		return std::log(mu / (1.0 - mu));
	}
	if (family == "poisson" || family == "negbin") {
		return std::log(std::max(mu, 1e-10));
	}
	return mu; // identity for gaussian, student
}



// =====================================================================
// Scores of one response vector (see the header): the grid histogram of
// its residuals, from which the K-S distance at the grid points follows,
// and its outlier count.
// =====================================================================

// Sorts the m simulated values of one observation with their indices (least significant digit radix sort on the
// order-preserving 64-bit image of the doubles, skipping the digits all values share). Equal doubles have equal
// keys (-0 is mapped to +0 first), so runs of equal keys are runs of equal values.
struct ValueSorter
{
	std::vector<std::pair<uint64_t, int>> a, b;
	std::vector<uint32_t> count;

	explicit ValueSorter(int m) : a((size_t) m), b((size_t) m), count(256) { }

	static uint64_t key(double v)
	{
		if (v == 0) v = 0.0;   // -0 == +0
		uint64_t u;
		std::memcpy(&u, &v, sizeof u);
		return (u & 0x8000000000000000ull) ? ~u : (u | 0x8000000000000000ull);
	}

	const std::vector<std::pair<uint64_t, int>> &sort(const double *c, int m)
	{
		for (int s = 0; s < m; s++) a[(size_t) s] = { key(c[s]), s };
		for (int shift = 0; shift < 64; shift += 8)
		{
			std::fill(count.begin(), count.end(), 0);
			for (int s = 0; s < m; s++) count[(a[(size_t) s].first >> shift) & 0xff]++;
			if (count[(a[0].first >> shift) & 0xff] == (uint32_t) m) continue;   // all share this digit
			uint32_t pos = 0;
			for (auto &c_k : count) { uint32_t t = c_k; c_k = pos; pos += t; }
			for (int s = 0; s < m; s++) b[count[(a[(size_t) s].first >> shift) & 0xff]++] = a[(size_t) s];
			a.swap(b);
		}
		return a;
	}
};

struct GridScorer
{
	int nsim = 0;
	std::vector<double> grid;     // g_k = clamp(k/m, 1e-10, 1 - 1e-10), k = 0..m: where residuals on the grid lie
	double outlier_lo = 0, outlier_hi = 1;

	explicit GridScorer(int m) : nsim(m), grid((size_t) m + 1)
	{
		for (int k = 0; k <= m; k++) grid[(size_t) k] = std::clamp(double(k) / double(m), 1e-10, 1.0 - 1e-10);
		outlier_lo = 1.0 / (m + 1);
		outlier_hi = 1.0 - outlier_lo;
	}

	// Cell of a residual r: k with g_k <= r < g_{k+1} (k = m: r = g_m); on_grid when r == g_k.
	int cell(double r, bool &on_grid) const
	{
		int k = (int) std::floor(r * nsim);
		k = std::clamp(k, 0, nsim);
		while (k > 0 && r < grid[(size_t) k]) k--;
		while (k < nsim && r >= grid[(size_t) k + 1]) k++;
		on_grid = (r == grid[(size_t) k]);
		return k;
	}

	bool is_outlier(double r) const { return r < outlier_lo || r > outlier_hi; }

	// K-S distance at the grid points from the counts of one vector: on[k] residuals equal to g_k, between[k]
	// strictly between g_k and g_{k+1}; Fn[F] = double(F) / n, F = 0..n. At every grid point g_k, with F- the
	// residuals below g_k and F+ those at most g_k, the candidates are F+/n - g_k and g_k - F-/n. For residuals that
	// all lie on the grid this is, operation for operation, the statistic of ks_test_uniform. A grid point with no
	// residual on it nor in the cells on either side is skipped: there F- = F+ equal F+ at g_{k-1} and F- at
	// g_{k+1}, so its candidates are below theirs and cannot change the maximum.
	double distance(const uint32_t *on, const uint32_t *between, const std::vector<double> &Fn) const
	{
		double d_plus = 0, d_minus = 0;
		size_t F = 0;   // residuals below g_k
		for (int k = 0; k <= nsim; k++)
		{
			if (on[k] == 0 && between[k] == 0 && (k == 0 || between[k - 1] == 0)) continue;
			const double gk = grid[(size_t) k];
			d_minus = std::max(d_minus, gk - Fn[F]);
			F += on[k];
			d_plus = std::max(d_plus, Fn[F] - gk);
			F += between[k];
		}
		return std::max(d_plus, d_minus);
	}

	// The same distance times n m, exactly, in integers: the grid point k/m and the empirical distribution F/n give
	// the candidates k n - F m and F m - k n. The Monte Carlo p-value compares these numerators, so that equal
	// statistics are counted as ties whatever the rounding of the doubles (a floating-point comparison counted only
	// some of them), and the comparison is the same on every platform. The end points are taken as 0 and 1, not as
	// their clamped values 1e-10 and 1 - 1e-10 (which shift the double statistic by 1e-10 at most): the clamping
	// only keeps the residuals inside (0, 1) and is not part of the statistic.
	int64_t distance_scaled(const uint32_t *on, const uint32_t *between, int64_t n) const
	{
		const int64_t m = nsim;
		int64_t best = 0;
		int64_t F = 0;   // residuals below g_k
		for (int k = 0; k <= nsim; k++)
		{
			if (on[k] == 0 && between[k] == 0 && (k == 0 || between[k - 1] == 0)) continue;
			best = std::max(best, int64_t(k) * n - F * m);
			F += on[k];
			best = std::max(best, F * m - int64_t(k) * n);
			F += between[k];
		}
		return best;
	}
};


// =====================================================================
// Families and samplers
// =====================================================================

enum class SimFamily { Gaussian, Binomial, Poisson, NegBin, Beta, Student };

static SimFamily sim_family(const String &family)
{
	if (family == "gaussian") return SimFamily::Gaussian;
	if (family == "binomial") return SimFamily::Binomial;
	if (family == "poisson") return SimFamily::Poisson;
	if (family == "negbin") return SimFamily::NegBin;
	if (family == "beta") return SimFamily::Beta;
	if (family == "student") return SimFamily::Student;
	throw std::runtime_error("Residual diagnostics are not available for the family of this model.");
}

static double linkinv(double eta, SimFamily f)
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

// One simulated response with mean mu (the clamps are those of the earlier samplers).
static inline double simulate_one(RandomStream &r, double mu, SimFamily f, double disp0, double disp1)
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
		return std::clamp(r.beta(mu * disp0, (1.0 - mu) * disp0), 1e-10, 1.0 - 1e-10);
	}
	case SimFamily::Student:
		return mu + disp0 * r.student_t(disp1);
	}
	return mu;
}

// Kinds of the random streams (sampling.hpp, stream_key): ASCII words.
static constexpr uint64_t STREAM_RESPONSE = 0x726573706f6e7365ull;   // "response"
static constexpr uint64_t STREAM_RANDOM_EFFECTS = 0x72616e646f6d6566ull;   // "randomef"
static constexpr uint64_t STREAM_TIES = 0x7469657373747265ull;   // "tiesstre"

// A hash of the observed response (its bit patterns, -0 read as +0), which seeds the streams of the tied residuals.
static uint64_t response_hash(const std::vector<double> &y)
{
	uint64_t h = mix64((uint64_t) y.size());
	for (double v : y)
	{
		if (v == 0) v = 0.0;
		uint64_t u;
		std::memcpy(&u, &v, sizeof u);
		h = mix64(h ^ u);
	}
	return h;
}


// =====================================================================
// Random effects redrawn in the simulations
// =====================================================================

// One grouping factor of a (... | g) term, or one random-effect smooth s(g, bs = "re"), whose coefficients are
// drawn afresh for every simulation: b_j = L z_j, z_j ~ N(0, I), for every level j.
struct GroupDraw
{
	intptr_t nterms = 1;
	intptr_t nlevels = 0;
	Eigen::MatrixXd L;                  // nterms × nterms Cholesky factor
	std::vector<intptr_t> indices;      // per-observation level index [0, nlevels)
	std::vector<double> Z;              // n × nterms, row-major
	intptr_t offset = 0;                // position of the group's coefficients among those of a simulation
};

// s(g, bs = "re") and the random smooths s(x, g, bs = "fs").
static bool is_re_smooth(const Model::SmoothResult &sm)
{
	return sm.is_random_smooth();
}

static const char *refit_message =
	"Residual diagnostics need the model to be refitted: it was saved by an earlier version, which did not keep "
	"the design of its random effects.";

static const char *perfect_fit_message =
	"Residual diagnostics are not available for this model: it fits the data exactly (its residual standard "
	"deviation is zero to machine precision), so the scaled residuals are not defined.";

} // anonymous namespace


// =====================================================================
// Input of the simulation
// =====================================================================

struct ScaledResidualInput
{
	ScaledResidualOptions opt;
	SimFamily family = SimFamily::Gaussian;
	intptr_t n = 0;
	std::vector<double> y;
	std::vector<double> mean;           // mean of each observation when nothing is redrawn (the fitted values)
	std::vector<double> eta_fixed;      // X beta + offset without the redrawn random effects (link scale)
	std::vector<double> reference;      // reference of the dispersion test (fixed-effects predictions)
	std::vector<double> fixed_predictions;
	bool unconditional = false;
	std::vector<GroupDraw> groups;
	intptr_t n_coefs = 0;               // random-effect coefficients drawn per simulation
	double disp0 = 0, disp1 = 0;
	uint64_t ties_seed = 0;
	bool dispersion_informative = false;
	double dispersion_correction = 1;   // Poisson: the factor applied to the observed spread (1: none)
	std::string dispersion_correction_method;
	double coefficients = 0;            // p: estimated coefficients not redrawn in the simulations
	// AR(1) Gaussian GAMs: everything is on the decorrelated scale (see prepare_scaled_residuals). ar_start[i] is 1
	// where a series starts; empty without AR(1). y, mean and reference are then already transformed; eta_fixed is
	// not (the engine transforms the simulated means, which include the redrawn random effects).
	double ar_rho = 0;
	std::vector<char> ar_start;
};

bool dispersion_test_informative(const String &family)
{
	return family == "poisson";
}

double min_obs_per_coefficient_dispersion()
{
	return 5;
}

bool residual_test_reliable(ResidualTest test, double n, double p)
{
	if (!(p > 0)) return true;
	if (test == ResidualTest::Dispersion) return !(n / p < min_obs_per_coefficient_dispersion());
	return !(p / std::sqrt(n) > max_coefficients_per_sqrt_n);
}

// 2000 -> "2,000"; 4.5 -> "4.5".
static std::string format_count(double v)
{
	char buf[64];
	if (v != std::floor(v) || v > 1e15) { std::snprintf(buf, sizeof buf, "%.1f", v); return buf; }
	std::snprintf(buf, sizeof buf, "%.0f", v);
	std::string s(buf), out;
	const int len = (int) s.size();
	for (int i = 0; i < len; i++)
	{
		out += s[(size_t) i];
		if ((len - i - 1) % 3 == 0 && i < len - 1) out += ',';
	}
	return out;
}

std::string too_many_coefficients_note(double p, double n)
{
	return "Too many estimated coefficients (" + format_count(p) + ") for the number of observations (" +
	       format_count(n) + ") for this test to be reliable.";
}

const char *dispersion_not_informative_note(const String &family)
{
	if (family == "binomial")
		return "Not informative for 0/1 responses: their variance is fixed by their mean, so the spread of the raw "
		       "residuals cannot show over- or underdispersion.";
	return "Not informative for this family: its scale parameter is estimated from the same residuals, so the test "
	       "cannot detect over- or underdispersion.";
}

std::shared_ptr<const ScaledResidualInput> prepare_scaled_residuals(const Model &m, const ScaledResidualOptions &opt)
{
	if (m.nobs == 0 || m.y.empty() || m.fitted.empty())
		throw std::runtime_error("Residual diagnostics are not available: this model carries no fitted data.");
	if (opt.nsim < 2 || opt.nsim > 5000)
		throw std::runtime_error("The number of simulations of the scaled residuals must be between 2 and 5000.");

	auto in = std::make_shared<ScaledResidualInput>();
	in->opt = opt;
	in->family = sim_family(m.family);
	in->dispersion_informative = dispersion_test_informative(m.family);
	const intptr_t n = m.nobs;
	in->n = n;
	in->y.assign(m.y.data(), m.y.data() + n);
	in->mean.assign(m.fitted.data(), m.fitted.data() + n);

	// ── Dispersion parameters; a scale of zero (audit A8-F9) ─────────
	if (in->family == SimFamily::Gaussian || in->family == SimFamily::Student)
	{
		// R's rule for an essentially perfect fit (summary.lm, as the fit's own warning): the residual variance is
		// below 1e-30 (mean(f)^2 + var(f)), f the fitted values. Every simulation would then lie within a few
		// units of 1e-10 of its fitted value and the residuals would all be 0 or 1.
		const double scale = (in->family == SimFamily::Gaussian) ? m.rse : m.sigma;
		double fm = 0, fv = 0;
		for (intptr_t i = 0; i < n; i++) fm += in->mean[i];
		fm /= double(n);
		for (intptr_t i = 0; i < n; i++) fv += (in->mean[i] - fm) * (in->mean[i] - fm);
		fv /= double(std::max<intptr_t>(n - 1, 1));
		if (!(scale * scale >= 1e-30 * (fm * fm + fv)) || !(scale > 0))
			throw std::runtime_error(perfect_fit_message);
	}
	if (in->family == SimFamily::Gaussian)      in->disp0 = std::max(m.rse, 1e-10);
	else if (in->family == SimFamily::NegBin)   in->disp0 = std::max(m.theta, 1e-10);
	else if (in->family == SimFamily::Beta)     in->disp0 = std::max(m.phi, 1e-10);
	else if (in->family == SimFamily::Student) {
		in->disp0 = std::max(m.sigma, 1e-10);
		in->disp1 = std::max(m.nu, 1.01);
	}

	// ── Determine simulation mode ───────────────────────────────────
	//
	// Random effects are simulated unconditionally: they are redrawn for every simulated data set (see the header).
	// For (... | g) terms this needs the random-effects design (Z_design, indices, cov_chol) that is populated at fit
	// time and saved with the model; for random-effect smooths s(g, bs = "re"), the columns of the smooth in X and
	// its smoothing parameter. If they are missing (a model loaded from a file written before they were saved), the
	// residuals are refused rather than computed by another kind of simulation, and the user is asked to refit.
	bool redraw_groups = false;
	if (m.has_random_effects() && !m.beta.empty())
	{
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			const auto &re = m.random_effects[g];
			if (re.indices.empty() || re.Z_design.empty() || re.cov_chol.empty() || re.conditional_modes.empty())
				throw std::runtime_error(refit_message);
		}
		redraw_groups = true;
	}

	std::vector<intptr_t> re_smooths;
	for (intptr_t t = 0; t < m.smooth_terms.size(); t++)
		if (is_re_smooth(m.smooth_terms[t])) re_smooths.push_back(t);
	const bool redraw_smooths = !re_smooths.empty() && !m.beta.empty();
	if (redraw_smooths)
	{
		if (m.X.empty() || m.X.ndim() != 2 || m.X.nrow() != n || m.X.ncol() != m.beta.size()
		    || m.smooth_log_lambda.size() != m.smooth_lambda_count())
			throw std::runtime_error(refit_message);
	}
	in->unconditional = redraw_groups || redraw_smooths;

	// ── Fixed-effects linear predictor and Cholesky factors ─────────
	if (redraw_groups)
	{
		// η_fixed = Xβ̂ + offset (fixed effects and smooth bases, not the random effects).
		in->eta_fixed.resize((size_t) n);
		if (!m.X.empty())
		{
			intptr_t p = m.beta.size();
			// The column count of X matches β for every model fitted by this version; models of earlier versions
			// stored the fixed-effects block only.
			if (m.X.ndim() == 2 && m.X.ncol() != p)
				p = m.nfixed;
			Eigen::Map<const Eigen::MatrixXd> Xm(m.X.data(), n, p);
			Eigen::Map<const Eigen::VectorXd> bm(m.beta.data(), p);
			Eigen::VectorXd Xb = Xm * bm;
			for (intptr_t i = 0; i < n; i++)
			{
				in->eta_fixed[i] = Xb[i];
				if (!m.offset.empty()) in->eta_fixed[i] += m.offset[i];
			}
		}
		else
		{
			// X is not in the file: η_fixed = link(fitted) − Z b̂ (the offset is in the fitted values).
			for (intptr_t i = 0; i < n; i++)
			{
				double eta_full_i = link_fn(m.fitted[i], m.family);
				double Zu = 0.0;
				for (intptr_t g = 0; g < m.random_effects.size(); g++)
				{
					const auto &re = m.random_effects[g];
					intptr_t j = re.indices[i];
					for (intptr_t t = 0; t < re.nterms; t++)
						Zu += re.Z_design[i * re.nterms + t] * re.conditional_modes.data()[j * re.nterms + t];
				}
				in->eta_fixed[i] = eta_full_i - Zu;
			}
		}

		// Cholesky factors from each group's cov_chol (packed lower triangle).
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			const auto &re = m.random_effects[g];
			GroupDraw gd;
			gd.nterms = re.nterms;
			gd.nlevels = re.nlevels;
			gd.L = Eigen::MatrixXd::Zero(re.nterms, re.nterms);
			intptr_t idx = 0;
			for (intptr_t r = 0; r < re.nterms; r++)
				for (intptr_t c = 0; c <= r; c++)
					gd.L(r, c) = re.cov_chol.data()[idx++];
			gd.indices.assign(re.indices.begin(), re.indices.begin() + n);
			gd.Z.assign(re.Z_design.begin(), re.Z_design.begin() + n * re.nterms);
			in->groups.push_back(std::move(gd));
		}
	}
	else if (redraw_smooths)
	{
		// Random-effect smooths: η_fixed = Xβ̂ + offset without the columns of the s(g, bs = "re") terms. Each such
		// term has an identity penalty with smoothing parameter λ (S_scale = 1), so its coefficients have the prior
		// N(0, scale/λ) that the fitter's Bayesian covariance implies (Vp = scale (X'WX + S_λ)⁻¹: scale = σ̂² for
		// Gaussian fits, 1 for the others, whose dispersion parameters are in the likelihood): the variance of the
		// random effect, as mgcv's gam.vcomp gives it. Its basis is an indicator (or a numeric by-variable) of the
		// level: one non-zero column per row.
		in->eta_fixed.resize((size_t) n);
		const intptr_t p = m.beta.size();
		std::vector<char> drop((size_t) p, 0);
		for (intptr_t t : re_smooths)
		{
			const auto &sm = m.smooth_terms[t];
			for (intptr_t c = sm.col_start; c < sm.col_start + sm.col_count; c++) drop[(size_t) c] = 1;
		}
		const double *X = m.X.data();   // column-major n × p
		for (intptr_t i = 0; i < n; i++)
		{
			double e = 0;
			for (intptr_t c = 0; c < p; c++)
				if (!drop[(size_t) c]) e += X[c * n + i] * m.beta[c];
			if (!m.offset.empty()) e += m.offset[i];
			in->eta_fixed[i] = e;
		}
		const double scale = (m.family == "gaussian") ? m.rse * m.rse : 1.0;
		for (intptr_t t : re_smooths)
		{
			const auto &sm = m.smooth_terms[t];
			if (sm.is_factor_smooth())
			{
				// A random smooth s(x, g, bs = "fs"): K coefficients per level of g
				// (k_eff = K J), whose penalties are diagonal (build_fs_basis,
				// build_fs_tp_basis): the wiggliness on the first K − M, a ridge on
				// each of the last M (M = 2 on the cubic basis, 1 on the thin plate
				// basis with m = 1).
				// Coefficient t of a level has the prior N(0, scale / (λ_m d_m)),
				// with λ_m the smoothing parameter of its penalty and d_m the
				// diagonal of that penalty once scaled: each of the variance
				// components is redrawn from its own smoothing parameter, and the
				// curve of each level is drawn afresh. Its row of X is the level's
				// block (zero for the rows of other levels of a by-factor).
				const auto &bd = sm.basis_data;
				const intptr_t K = bd.k;
				const intptr_t npen = bd.fs_penalty_count(), M = npen - 1;
				if (K < M + 1 || M < 1 || (intptr_t) bd.penalty_diag.size() != npen || sm.col_count % K != 0)
					throw std::runtime_error(refit_message);
				const intptr_t off = m.smooth_lambda_offset(t);
				GroupDraw gd;
				gd.nterms = K;
				gd.nlevels = sm.col_count / K;
				gd.L = Eigen::MatrixXd::Zero(K, K);
				for (intptr_t c = 0; c < K; c++)
				{
					const intptr_t pm = (c < K - M) ? 0 : 1 + (c - (K - M));
					const double prec = std::pow(10.0, m.smooth_log_lambda[off + pm]) * bd.penalty_diag[(size_t) pm];
					gd.L(c, c) = prec > 0 ? std::sqrt(scale / prec) : 0.0;
				}
				gd.indices.assign((size_t) n, 0);
				gd.Z.assign((size_t) (n * K), 0.0);
				for (intptr_t i = 0; i < n; i++)
				{
					for (intptr_t j = 0; j < gd.nlevels; j++)
					{
						bool nz = false;
						for (intptr_t c = 0; c < K && !nz; c++) nz = X[(sm.col_start + j * K + c) * n + i] != 0;
						if (!nz) continue;
						gd.indices[(size_t) i] = j;
						for (intptr_t c = 0; c < K; c++) gd.Z[(size_t) (i * K + c)] = X[(sm.col_start + j * K + c) * n + i];
						break;
					}
				}
				in->groups.push_back(std::move(gd));
				continue;
			}
			const double log10_lambda = m.smooth_log_lambda[m.smooth_lambda_offset(t)];
			const double variance = scale / std::pow(10.0, log10_lambda);
			GroupDraw gd;
			gd.nterms = 1;
			gd.nlevels = sm.col_count;
			gd.L = Eigen::MatrixXd::Constant(1, 1, std::sqrt(std::max(variance, 0.0)));
			gd.indices.assign((size_t) n, 0);
			gd.Z.assign((size_t) n, 0.0);
			for (intptr_t i = 0; i < n; i++)
			{
				for (intptr_t j = 0; j < sm.col_count; j++)
				{
					double v = X[(sm.col_start + j) * n + i];
					if (v != 0) { gd.indices[(size_t) i] = j; gd.Z[(size_t) i] = v; break; }
				}
			}
			in->groups.push_back(std::move(gd));
		}
	}
	for (auto &gd : in->groups) { gd.offset = in->n_coefs; in->n_coefs += gd.nlevels * gd.nterms; }

	// ── Reference of the dispersion test, fixed-effects predictions ──
	//
	// DHARMa's spread statistic, var(y - fitted) / expectedVar, uses the MARGINAL fit as the reference for lme4 and
	// glmmTMB fits (predict(re.form = ~0) in DHARMa's getFitted.default), NOT the conditional fit Xβ̂ + Zb̂. Using
	// the conditional fit introduces a degrees-of-freedom bias: var(y_obs - (Xβ̂+Zb̂)) is systematically smaller than
	// σ² because the
	// conditional modes absorb part of the residual noise (the familiar (n - edf)/(n - 1) shrinkage of the sample
	// residual variance). The marginal reference avoids this because it does not subtract any quantity that was
	// fitted to y by the random effects:
	//
	//   var(y_obs - Xβ̂)     ≈ var(Zu_true) + σ²   (no dof bias from the random effects)
	//   var(sim_k  - Xβ̂)    ≈ var(Zu) + σ²       (unconditional simulation)
	//
	// The same holds for random-effect smooths, which are simulated unconditionally too: their reference leaves them
	// out. This is Phonometrica's choice, not DHARMa's: for a gam, DHARMa's getFitted.gam keeps the smooths. For
	// non-identity links, linkinv(Xβ̂) is not the marginal mean (Jensen's inequality); DHARMa uses the same
	// approximation.
	//
	// The same values (response scale) are the fixed-effects predictions, whose ranks are the x axis of the plot
	// against the predictions (as DHARMa's for lme4 and glmmTMB fits, predict(type = "response", re.form = ~0)). For
	// models without random effects that axis keeps the fitted values.
	in->reference.resize((size_t) n);
	if (in->unconditional)
	{
		for (intptr_t i = 0; i < n; i++) in->reference[i] = linkinv(in->eta_fixed[i], in->family);
	}
	else if (!m.X.empty() && !m.beta.empty())
	{
		intptr_t p = m.beta.size();
		if (m.X.ndim() == 2 && m.X.ncol() != p) p = m.nfixed;
		Eigen::Map<const Eigen::MatrixXd> Xm(m.X.data(), n, p);
		Eigen::Map<const Eigen::VectorXd> bm(m.beta.data(), p);
		Eigen::VectorXd Xb = Xm * bm;
		for (intptr_t i = 0; i < n; i++)
		{
			double eta_i = Xb[i];
			if (!m.offset.empty()) eta_i += m.offset[i];
			in->reference[i] = linkinv(eta_i, in->family);
		}
	}
	else
	{
		// Fixed-effects model loaded from a file without X: the fitted values are linkinv(Xβ + offset).
		for (intptr_t i = 0; i < n; i++) in->reference[i] = m.fitted[i];
	}
	in->fixed_predictions = in->unconditional ? in->reference : in->mean;

	// ── AR(1) residuals: the decorrelated scale ──────────────────────
	// The residuals of one series of an AR(1) GAM are autocorrelated; simulations that draw independent responses
	// around the fitted values give residuals whose marginal distribution is right but which are correlated within a
	// series (lag-1 correlation 0.69 in the audit's design, A4 V15), so every test that assumes independent residuals
	// rejects too often. Instead the simulated responses follow the fitted AR(1) process (stationary, marginal
	// variance sigma-hat^2, as the fit's scale), and the observed and simulated responses are both passed through the
	// fit's transform, series by series: the first row unchanged, then (v_t - rho v_t-1) / sqrt(1 - rho^2) (bam's
	// AR.resid, the normalized residuals). The transform of a simulated AR(1) response is its transformed mean plus
	// an independent N(0, sigma-hat^2) draw, so it is simulated as such: at row t of a series, mean
	// (mu_t - rho mu_t-1) / sqrt(1 - rho^2), with mu the simulated mean of that simulation (the fitted values, or the
	// fixed effects plus the redrawn random effects). The residual is the rank of the transformed observation among
	// the transformed simulations: under a correct model, the PIT of the normalized residuals, independent within a
	// series. The dispersion test and the plot against the predictions use the same residuals; the spread is that
	// of the transformed responses around the transformed reference. The x axis of the plot keeps the untransformed
	// predictions. The transform is adapted from mgcv 1.9-3's bam.fit and AR.resid (Copyright (C) Simon N. Wood;
	// GNU GPL version 2 or later; see the header), as Model::compute_ar_residuals.
	if (m.has_ar() && in->family == SimFamily::Gaussian && std::abs(m.ar.rho) < 1)
	{
		in->ar_rho = m.ar.rho;
		in->ar_start.assign((size_t) n, 0);
		in->ar_start[0] = 1;
		for (auto i : m.ar_starts) if (i >= 0 && i < n) in->ar_start[(size_t) i] = 1;
		const double ld = 1.0 / std::sqrt(1.0 - in->ar_rho * in->ar_rho);
		auto transform = [&](std::vector<double> &v) {
			for (intptr_t i = n - 1; i > 0; i--)
				if (!in->ar_start[(size_t) i]) v[(size_t) i] = (v[(size_t) i] - in->ar_rho * v[(size_t) i - 1]) * ld;
		};
		transform(in->y);
		transform(in->mean);
		transform(in->reference);
	}

	// ── Coefficients estimated from y that the simulations do not redraw ──
	// The fixed effects; for a model with smooths, the parametric columns and the effective degrees of freedom of
	// the smooths that are not random-effect smooths (those are redrawn, and left out of the reference). A fitted
	// model has no aliased column: the fit refuses a design whose columns are collinear.
	{
		double p = (double) m.beta.size();
		if (m.has_random_effects()) p = (double) m.nfixed;
		if (!m.smooth_terms.empty())
		{
			double cols = 0, edf = 0;
			for (intptr_t t = 0; t < m.smooth_terms.size(); t++)
			{
				const auto &sm = m.smooth_terms[t];
				cols += (double) sm.col_count;
				if (!is_re_smooth(sm)) edf += sm.edf;
			}
			p = (double) m.beta.size() - cols + edf;
		}
		in->coefficients = std::max(p, 0.0);
	}

	// ── Correction of the observed spread of a Poisson fit (A8-F6) ──
	// E sum (y_i - mu-hat_i)^2 is about sum mu_i (1 - h_ii), h the hat matrix of the fit, while the simulated
	// responses vary around a reference that was not fitted to them (sum mu_i). For a GLM without smooths or random
	// effects: h_ii = mu_i x_i' A^-1 x_i, A = X'WX, W = diag(mu), so sum mu_i h_ii = trace(A^-1 X' W^2 X), and the
	// observed spread is multiplied by sum mu / (sum mu - sum mu_i h_ii).
	// For a GAM fitted by REML or UBRE whose smooths are all kept in the reference (no random-effect smooth or random
	// smooth, which are redrawn), the penalised fit is mu-hat - mu ~ W X P X'(y - mu), P = (X'WX + S_lambda)^-1 = Vp
	// (the stored covariance; scale 1 for Poisson), and E sum (y_i - mu-hat_i)^2 ~ sum mu_i (1 - 2 h_i + g_i),
	// h_i = mu_i x_i' P x_i, g_i = mu_i x_i' P X'WX P x_i (g = h without penalty, which gives back the GLM rule):
	// sum mu_i h_i = trace(P B), sum mu_i g_i = trace(P A P B), A = X'WX, B = X'W^2 X. The EDF-based (n - 1)/(n - p)
	// weights every observation alike while the statistic is dominated by the large means, which also have the large
	// leverages: on correct Poisson GAMs it left the mean corrected ratio at about 0.92 (audit A4, check_hat.R).
	// Otherwise (mixed models, where the test is conservative anyway; GAMs with redrawn random-effect smooths, and
	// Bayesian GAMs): (n - 1)/(n - p).
	if (in->family == SimFamily::Poisson)
	{
		bool done = false;
		const intptr_t p = m.beta.size();
		if (!m.has_random_effects() && !m.smooth_terms.empty() && !in->unconditional && !m.is_bayesian()
		    && !m.X.empty() && m.X.ndim() == 2 && m.X.nrow() == n && m.X.ncol() == p && p > 0
		    && m.vcov.ndim() == 2 && m.vcov.nrow() == p && m.vcov.ncol() == p)
		{
			Eigen::Map<const Eigen::MatrixXd> X(m.X.data(), n, p);
			Eigen::Map<const Eigen::VectorXd> mu(in->mean.data(), n);
			Eigen::MatrixXd P(p, p);
			for (intptr_t a = 0; a < p; a++)
				for (intptr_t b = 0; b < p; b++) P(a, b) = m.vcov.data()[a * p + b];
			P = 0.5 * (P + P.transpose()).eval();
			const Eigen::MatrixXd WX = mu.asDiagonal() * X;
			const Eigen::MatrixXd A = X.transpose() * WX;
			const Eigen::MatrixXd B = WX.transpose() * WX;
			const Eigen::MatrixXd PB = P * B;
			const double sum_h = PB.trace();
			const double sum_g = (P * A * PB).trace();
			const double sum_mu = mu.sum();
			const double expected = sum_mu - 2.0 * sum_h + sum_g;
			if (std::isfinite(expected) && expected > 0 && sum_h >= 0 && sum_g >= 0)
			{
				in->dispersion_correction = sum_mu / expected;
				in->dispersion_correction_method = "leverage";
				done = true;
			}
		}
		if (!m.has_random_effects() && m.smooth_terms.empty() && !m.X.empty() && m.X.ndim() == 2 && m.X.nrow() == n
		    && m.X.ncol() == p && p > 0 && p < n)
		{
			Eigen::Map<const Eigen::MatrixXd> X(m.X.data(), n, p);
			Eigen::Map<const Eigen::VectorXd> mu(in->mean.data(), n);
			const Eigen::MatrixXd WX = mu.asDiagonal() * X;
			const Eigen::MatrixXd A = X.transpose() * WX;
			const Eigen::MatrixXd B = WX.transpose() * WX;
			Eigen::LLT<Eigen::MatrixXd> llt(A);
			if (llt.info() == Eigen::Success)
			{
				const double trace = llt.solve(B).trace();
				const double sum_mu = mu.sum();
				if (sum_mu - trace > 0 && trace >= 0)
				{
					in->dispersion_correction = sum_mu / (sum_mu - trace);
					in->dispersion_correction_method = "leverage";
					done = true;
				}
			}
		}
		if (!done && double(n) > in->coefficients + 1)
		{
			in->dispersion_correction = double(n - 1) / (double(n) - in->coefficients);
			in->dispersion_correction_method = "coefficients";
		}
	}
	in->ties_seed = (uint64_t) opt.seed ^ response_hash(in->y);
	return in;
}


namespace {

// Runs f(thread, begin, end) over [0, count) in chunks of at most `chunk`, on up to `threads` threads (the calling
// one included). The chunks are taken in any order: f must write only what belongs to its chunk.
template <class F>
static void parallel_chunks(int threads, intptr_t count, intptr_t chunk, F &&f)
{
	if (count <= 0) return;
	threads = (int) std::min<intptr_t>(threads, (count + chunk - 1) / chunk);
	if (threads <= 1)
	{
		for (intptr_t b = 0; b < count; b += chunk) f(0, b, std::min(count, b + chunk));
		return;
	}
	std::atomic<intptr_t> next{0};
	auto work = [&](int t) {
		for (;;)
		{
			intptr_t b = next.fetch_add(chunk);
			if (b >= count) break;
			f(t, b, std::min(count, b + chunk));
		}
	};
	std::vector<std::thread> pool;
	pool.reserve((size_t) threads - 1);
	for (int t = 1; t < threads; t++) pool.emplace_back(work, t);
	work(0);
	for (auto &th : pool) th.join();
}

// Running mean and sum of squared deviations of the values y*_s[i] - r[i] of one vector over the observations seen so
// far, merged block by block (Chan, Golub & LeVeque 1979) in the order of the blocks.
struct Spread
{
	double mean = 0, m2 = 0;

	void merge(intptr_t n_before, intptr_t n_block, double block_mean, double block_m2)
	{
		if (n_before == 0) { mean = block_mean; m2 = block_m2; return; }
		const double n = double(n_before + n_block);
		const double delta = block_mean - mean;
		mean += delta * (double(n_block) / n);
		m2 += block_m2 + delta * delta * (double(n_before) * double(n_block) / n);
	}
};

// Code of the residual of a simulated vector at one observation: its grid cell k (0..m), whether it lies on the grid
// point g_k, whether it is an outlier.
static constexpr uint16_t CODE_ON_GRID = 1u << 13, CODE_OUTLIER = 1u << 14, CODE_CELL = CODE_ON_GRID - 1;

} // anonymous namespace


// =====================================================================
// Simulation engine
// =====================================================================

ScaledResidualResult compute_scaled_residuals(const ScaledResidualInput &in)
{
	const intptr_t n = in.n;
	const int NSIM = in.opt.nsim;
	const uint64_t seed = in.opt.seed;
	int threads = in.opt.threads;
	if (threads <= 0) threads = (int) std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
	auto check_cancel = [&]() {
		if (in.opt.cancel && in.opt.cancel->load(std::memory_order_relaxed)) throw ScaledResidualsCancelled();
	};

	ScaledResidualResult result;
	result.nsim = NSIM;
	result.seed = in.opt.seed;
	result.random_effects_redrawn = in.unconditional;
	result.dispersion_informative = in.dispersion_informative;
	result.residuals.resize(n);
	result.fixed_predictions.resize(n);
	for (intptr_t i = 0; i < n; i++) result.fixed_predictions[i] = in.fixed_predictions[i];

	// ── Random-effect coefficients of every simulation ──────────────
	//
	// Simulation s draws its coefficients from its own stream: for each group, for each level, b_j = L z_j. They are
	// stored coefficient by coefficient (coefs[c * m + s]), so that the m means of one observation are read in order.
	const intptr_t q = in.n_coefs;
	std::vector<double> coefs((size_t) q * (size_t) NSIM);
	if (q > 0)
	{
		parallel_chunks(threads, NSIM, 16, [&](int, intptr_t s0, intptr_t s1) {
			Eigen::VectorXd z, b;
			for (intptr_t s = s0; s < s1; s++)
			{
				RandomStream r(stream_key(seed, STREAM_RANDOM_EFFECTS, (uint64_t) s));
				for (const auto &gd : in.groups)
				{
					z.resize(gd.nterms);
					for (intptr_t j = 0; j < gd.nlevels; j++)
					{
						for (intptr_t t = 0; t < gd.nterms; t++) z[t] = r.normal();
						if (gd.nterms == 1)
						{
							coefs[(size_t)(gd.offset + j) * NSIM + s] = gd.L(0, 0) * z[0];
						}
						else
						{
							b.noalias() = gd.L.triangularView<Eigen::Lower>() * z;
							for (intptr_t t = 0; t < gd.nterms; t++)
								coefs[(size_t)(gd.offset + j * gd.nterms + t) * NSIM + s] = b[t];
						}
					}
				}
			}
		});
	}

	// ── Blocks of observations ──────────────────────────────────────
	//
	// The responses of observation i in the m simulations come from stream i, so a block of B observations is
	// simulated directly, observation by observation, in parallel (B × m values in memory at a time). For each block:
	//   A. (parallel over observations) simulate the m values of each observation, rank the observed value among
	//      them and each simulated value among the other m - 1 and the observed one (the tied residuals take their
	//      uniform draws from stream i of the ties), and code the residual of each simulated vector;
	//   B. (parallel over simulated vectors) add the codes to each vector's grid histogram and outlier count, and
	//      merge the block's spread statistics into each vector's;
	//   C. the same for the observed vector.
	const size_t block_bytes = size_t(32) << 20;
	intptr_t B = std::max<intptr_t>(1, intptr_t(block_bytes / (sizeof(double) * (size_t) NSIM)));
	if (B > n) B = n;

	if (NSIM > (int) CODE_CELL) throw std::runtime_error("Too many simulations.");
	std::vector<double> buf((size_t) B * (size_t) NSIM);       // buf[(i - i0) * m + s]
	std::vector<uint16_t> codes((size_t) B * (size_t) NSIM);
	std::vector<double> obs_pit((size_t) B);
	std::vector<int> obs_count_below((size_t) B), obs_count_equal((size_t) B);
	if (in.opt.keep_simulations) result.simulations.resize((size_t) n * (size_t) NSIM);

	const GridScorer scorer(NSIM);
	const size_t G = (size_t) NSIM + 1;
	std::vector<uint32_t> on_sim((size_t) NSIM * G, 0), between_sim((size_t) NSIM * G, 0);
	std::vector<uint32_t> on_obs(G, 0), between_obs(G, 0);
	std::vector<int> out_sim((size_t) NSIM, 0);
	std::vector<Spread> spread_sim((size_t) NSIM);
	Spread spread_obs;
	int n_outliers = 0;

	std::vector<ValueSorter> sorters;
	sorters.reserve((size_t) threads);
	for (int t = 0; t < threads; t++) sorters.emplace_back(NSIM);
	std::vector<double> t_min((size_t) threads, INFINITY), t_max((size_t) threads, -INFINITY);
	std::vector<std::vector<double>> t_eta((size_t) threads, std::vector<double>((size_t) NSIM));
	std::vector<std::vector<double>> t_eta_prev(in.ar_start.empty() ? 0 : (size_t) threads, std::vector<double>((size_t) NSIM));

	std::vector<double> Fn((size_t) n + 1);
	for (intptr_t F = 0; F <= n; F++) Fn[(size_t) F] = double(F) / n;

	for (intptr_t i0 = 0; i0 < n; i0 += B)
	{
		check_cancel();
		const intptr_t i1 = std::min(n, i0 + B);
		const intptr_t nb = i1 - i0;

		// A. Simulate and rank, observation by observation.
		parallel_chunks(threads, nb, 16, [&](int t, intptr_t b0, intptr_t b1) {
			ValueSorter &sorter = sorters[(size_t) t];
			double *eta = t_eta[(size_t) t].data();
			double lo = t_min[(size_t) t], hi = t_max[(size_t) t];
			for (intptr_t i = i0 + b0; i < i0 + b1; i++)
			{
				double *c = buf.data() + (size_t)(i - i0) * NSIM;
				RandomStream r(stream_key(seed, STREAM_RESPONSE, (uint64_t) i));
				if (in.unconditional)
				{
					// η_is = η_fixed,i + Σ_g z_g,i' b_g,level(i),s
					auto linear_predictor = [&](intptr_t row, double *out) {
						std::fill(out, out + NSIM, in.eta_fixed[(size_t) row]);
						for (const auto &gd : in.groups)
						{
							const intptr_t j = gd.indices[(size_t) row];
							for (intptr_t tt = 0; tt < gd.nterms; tt++)
							{
								const double z = gd.Z[(size_t)(row * gd.nterms + tt)];
								const double *bc = coefs.data() + (size_t)(gd.offset + j * gd.nterms + tt) * NSIM;
								for (int s = 0; s < NSIM; s++) out[s] += z * bc[s];
							}
						}
					};
					linear_predictor(i, eta);
					if (!in.ar_start.empty() && !in.ar_start[(size_t) i])
					{
						// AR(1): the transformed mean of simulation s (identity link; see prepare_scaled_residuals).
						double *eta_prev = t_eta_prev[(size_t) t].data();
						linear_predictor(i - 1, eta_prev);
						const double ld = 1.0 / std::sqrt(1.0 - in.ar_rho * in.ar_rho);
						for (int s = 0; s < NSIM; s++) eta[s] = (eta[s] - in.ar_rho * eta_prev[s]) * ld;
					}
					for (int s = 0; s < NSIM; s++)
						c[s] = simulate_one(r, linkinv(eta[s], in.family), in.family, in.disp0, in.disp1);
				}
				else
				{
					const double mu = in.mean[(size_t) i];
					for (int s = 0; s < NSIM; s++) c[s] = simulate_one(r, mu, in.family, in.disp0, in.disp1);
				}
				for (int s = 0; s < NSIM; s++) { lo = std::min(lo, c[s]); hi = std::max(hi, c[s]); }
				if (in.opt.keep_simulations)
					std::copy(c, c + NSIM, result.simulations.begin() + (ptrdiff_t)((size_t) i * NSIM));

				// Observed residual: the rank of y_i among its m simulations (adapted from DHARMa 0.4.7's getQuantile,
				// method = "PIT"; see the header):
				// lower = below / m, lowerOrEqual = (below + equal) / m; with ties, a uniform draw between the two.
				RandomStream ties(stream_key(in.ties_seed, STREAM_TIES, (uint64_t) i));
				const double y_obs = in.y[(size_t) i];
				int count_below = 0, count_equal = 0;
				for (int s = 0; s < NSIM; s++)
				{
					if (c[s] < y_obs) count_below++;
					else if (c[s] == y_obs) count_equal++;
				}
				double pit = (count_equal > 0) ? (double(count_below) + ties.uniform() * double(count_equal)) / double(NSIM)
				                               : double(count_below) / double(NSIM);
				obs_pit[(size_t)(i - i0)] = std::clamp(pit, 1e-10, 1.0 - 1e-10);
				obs_count_below[(size_t)(i - i0)] = count_below;
				obs_count_equal[(size_t)(i - i0)] = count_equal;

				// Residuals of the simulated vectors at observation i, coded.
				uint16_t *code = codes.data() + (size_t)(i - i0) * NSIM;
				const auto &sorted = sorter.sort(c, NSIM);
				for (int a = 0; a < NSIM; )
				{
					const uint64_t key = sorted[(size_t) a].first;
					const double v = c[sorted[(size_t) a].second];
					int b = a + 1;
					while (b < NSIM && sorted[(size_t) b].first == key) b++;
					const int below = a + (y_obs < v ? 1 : 0);
					const int equal = (b - a - 1) + (y_obs == v ? 1 : 0);
					for (int tt = a; tt < b; tt++)
					{
						const int s = sorted[(size_t) tt].second;
						double rr;
						int ks = below;
						bool on_grid = true;
						if (equal > 0) {
							rr = (double(below) + ties.uniform() * double(equal)) / double(NSIM);
							rr = std::clamp(rr, 1e-10, 1.0 - 1e-10);
							ks = scorer.cell(rr, on_grid);
						} else {
							rr = std::clamp(double(below) / double(NSIM), 1e-10, 1.0 - 1e-10);
						}
						code[s] = uint16_t(ks) | (on_grid ? CODE_ON_GRID : 0) | (scorer.is_outlier(rr) ? CODE_OUTLIER : 0);
					}
					a = b;
				}
			}
			t_min[(size_t) t] = lo;
			t_max[(size_t) t] = hi;
		});

		// B. Histograms, outlier counts and spreads of the simulated vectors, 16 vectors at a time.
		parallel_chunks(threads, NSIM, 16, [&](int, intptr_t s0, intptr_t s1) {
			double sum[16], m2[16];
			const int w = int(s1 - s0);
			for (int k = 0; k < w; k++) sum[k] = m2[k] = 0;
			for (intptr_t i = i0; i < i1; i++)
			{
				const uint16_t *code = codes.data() + (size_t)(i - i0) * NSIM + s0;
				const double *c = buf.data() + (size_t)(i - i0) * NSIM + s0;
				const double r = in.reference[(size_t) i];
				for (int k = 0; k < w; k++)
				{
					const size_t s = (size_t)(s0 + k);
					const uint16_t cd = code[k];
					((cd & CODE_ON_GRID) ? on_sim : between_sim)[s * G + (cd & CODE_CELL)]++;
					if (cd & CODE_OUTLIER) out_sim[s]++;
					sum[k] += c[k] - r;
				}
			}
			for (int k = 0; k < w; k++) sum[k] /= double(nb);   // block means
			for (intptr_t i = i0; i < i1; i++)
			{
				const double *c = buf.data() + (size_t)(i - i0) * NSIM + s0;
				const double r = in.reference[(size_t) i];
				for (int k = 0; k < w; k++) { const double d = (c[k] - r) - sum[k]; m2[k] += d * d; }
			}
			for (int k = 0; k < w; k++) spread_sim[(size_t)(s0 + k)].merge(i0, nb, sum[k], m2[k]);
		});

		// C. The observed vector.
		{
			double sum = 0, m2 = 0;
			for (intptr_t i = i0; i < i1; i++)
			{
				const double pit = obs_pit[(size_t)(i - i0)];
				result.residuals[i] = pit;
				bool on_grid = true;
				int k = (obs_count_equal[(size_t)(i - i0)] > 0) ? scorer.cell(pit, on_grid) : obs_count_below[(size_t)(i - i0)];
				(on_grid ? on_obs : between_obs)[(size_t) k]++;
				if (scorer.is_outlier(pit)) n_outliers++;
				sum += in.y[(size_t) i] - in.reference[(size_t) i];
			}
			sum /= double(nb);
			for (intptr_t i = i0; i < i1; i++)
			{
				const double d = (in.y[(size_t) i] - in.reference[(size_t) i]) - sum;
				m2 += d * d;
			}
			spread_obs.merge(i0, nb, sum, m2);
		}
	}
	check_cancel();

	// ── Monte Carlo tests ───────────────────────────────────────────
	// The statistics are reported as doubles and compared as exact integers (distance_scaled).
	result.ks_statistic = scorer.distance(on_obs.data(), between_obs.data(), Fn);
	const int64_t ks_obs_scaled = scorer.distance_scaled(on_obs.data(), between_obs.data(), (int64_t) n);
	result.ks_reference.resize((size_t) NSIM);
	int ks_ge = 0;
	for (int s = 0; s < NSIM; s++)
	{
		const uint32_t *on_s = on_sim.data() + (size_t) s * G, *between_s = between_sim.data() + (size_t) s * G;
		result.ks_reference[(size_t) s] = scorer.distance(on_s, between_s, Fn);
		if (scorer.distance_scaled(on_s, between_s, (int64_t) n) >= ks_obs_scaled) ks_ge++;
	}
	result.ks_pvalue = double(1 + ks_ge) / double(NSIM + 1);

	result.n_outliers = n_outliers;
	result.outlier_reference = out_sim;
	int out_ge = 0, out_le = 0;
	double out_sum = 0;
	for (int s = 0; s < NSIM; s++)
	{
		if (out_sim[(size_t) s] >= n_outliers) out_ge++;
		if (out_sim[(size_t) s] <= n_outliers) out_le++;
		out_sum += out_sim[(size_t) s];
	}
	const double p_more = double(1 + out_ge) / double(NSIM + 1);
	const double p_fewer = double(1 + out_le) / double(NSIM + 1);
	// Two-sided p-value as R's binom.test computes it, on the distribution of the counts over the m + 1 data sets:
	// the proportion of them whose count is no more frequent among them than the observed count (not twice the
	// smaller tail, which doubles the p-value when no count on the other side is as rare: audit A8-F3).
	{
		int max_count = n_outliers;
		for (int c : out_sim) max_count = std::max(max_count, c);
		std::vector<int> freq((size_t) max_count + 1, 0);
		freq[(size_t) n_outliers]++;
		for (int c : out_sim) freq[(size_t) c]++;
		const int f0 = freq[(size_t) n_outliers];
		int rare = 0;
		for (int c : out_sim) if (freq[(size_t) c] <= f0) rare++;
		result.outlier_pvalue = double(1 + rare) / double(NSIM + 1);
	}
	result.outlier_direction = (p_more < p_fewer) ? 1 : (p_fewer < p_more) ? -1 : 0;
	result.outliers_expected = out_sum / NSIM;

	// ── Classical tests, for comparison ─────────────────────────────
	auto [D, ks_p] = ks_test_uniform(result.residuals.data(), n);
	result.ks_statistic_classical = D;
	result.ks_pvalue_classical = ks_p;
	result.outlier_pvalue_binomial = outlier_test_binomial(n_outliers, n, NSIM);

	// ── Dispersion test (DHARMa simulation-based) ───────────────────
	std::vector<double> T_sim((size_t) NSIM);
	for (int s = 0; s < NSIM; s++) T_sim[(size_t) s] = n > 1 ? spread_sim[(size_t) s].m2 / double(n - 1) : 0.0;
	const double T_obs = n > 1 ? spread_obs.m2 / double(n - 1) : 0.0;
	const double sim_min = *std::min_element(t_min.begin(), t_min.end());
	const double sim_max = *std::max_element(t_max.begin(), t_max.end());
	const bool degenerate = !(sim_min < sim_max);
	auto [disp_ratio, disp_p] = dharma_dispersion_test(T_obs, T_sim, degenerate, n);
	result.dispersion_ratio_raw = result.dispersion_ratio = disp_ratio;
	result.dispersion_pvalue_raw = result.dispersion_pvalue = disp_p;
	result.coefficients = in.coefficients;
	result.obs_per_coefficient = in.coefficients > 0 ? double(n) / in.coefficients : INFINITY;
	result.ks_reliable = residual_test_reliable(ResidualTest::Uniformity, double(n), in.coefficients);
	result.outliers_reliable = residual_test_reliable(ResidualTest::Outliers, double(n), in.coefficients);
	result.dispersion_reliable = residual_test_reliable(ResidualTest::Dispersion, double(n), in.coefficients);
	if (!result.ks_reliable || !result.outliers_reliable || (in.dispersion_informative && !result.dispersion_reliable))
		result.guard_note = too_many_coefficients_note(in.coefficients, double(n));
	if (in.dispersion_correction != 1)
	{
		// The observed spread as if its reference had not been fitted to it (see prepare_scaled_residuals).
		auto [ratio_c, p_c] = dharma_dispersion_test(T_obs * in.dispersion_correction, T_sim, degenerate, n);
		result.dispersion_ratio = ratio_c;
		result.dispersion_pvalue = p_c;
		result.dispersion_corrected = true;
		result.dispersion_correction = in.dispersion_correction;
		result.dispersion_correction_method = in.dispersion_correction_method;
	}

	return result;
}


// =====================================================================
// Public API
// =====================================================================

ScaledResidualResult compute_scaled_residuals(const Model &m, const ScaledResidualOptions &options)
{
	return compute_scaled_residuals(*prepare_scaled_residuals(m, options));
}

ScaledResidualResult compute_scaled_residuals(const Model &m)
{
	return compute_scaled_residuals(m, ScaledResidualOptions());
}

} // namespace phonometrica::stats
