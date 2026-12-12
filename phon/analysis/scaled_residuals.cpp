/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * Portions of this file (scaled-residual construction, randomized PIT, and simulation-based tests for uniformity,     *
 * dispersion, and outliers) are derived from the DHARMa R package, whose authors are Florian Hartig, Lukas Lohse,     *
 * Melina de Souza Leite, and Cosmina Werneke.  DHARMa is distributed under the GPL-3 license, and those portions are  *
 * included here under the same terms.  Reference: Hartig, F. et al. DHARMa: Residual Diagnostics for Hierarchical     *
 * (Multi-Level / Mixed) Regression Models. https://CRAN.R-project.org/package=DHARMa                                  *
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

#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <boost/math/distributions/binomial.hpp>
#include <Eigen/Dense>
#include <phon/analysis/scaled_residuals.hpp>
#include <phon/utils/matrix.hpp>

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
// Derived from DHARMa::testDispersion(type = "DHARMa", refit = FALSE):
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
// variances (DHARMa returns 1 and 1 when expectedVar is 0, i.e. when every
// simulated response is the same; so does this function).
//
// The p-value is computed on the empirical distribution of T_k using
// DHARMa's getP() convention for "two.sided":
//   p = min(2 * min(P(T_k >= T_obs), P(T_k <= T_obs)), 1)
// where P is estimated by relative frequency across the m replicates.
//
// T_sim_unnorm[s] = var(y_sim_s - fitted) (divisor n - 1), computed by the
// caller simulation by simulation; T_obs_unnorm the same for y.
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
// 1e-7), p0 = 2/(m + 1).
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
// Scalar link / inverse link (used by simulation and PPC)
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

static double linkinv_fn(double eta, const String &family)
{
	if (family == "binomial" || family == "beta") {
		return 1.0 / (1.0 + std::exp(-eta));
	}
	if (family == "poisson" || family == "negbin") {
		return std::exp(std::clamp(eta, -30.0, 30.0));
	}
	return eta; // identity for gaussian, student
}


// =====================================================================
// Simulate one observation from Family(μ, disp)
// =====================================================================

static double simulate_one(double mu, const String &family,
                            double disp0, double disp1, std::mt19937 &rng)
{
	if (family == "gaussian")
	{
		std::normal_distribution<double> dist(mu, std::max(disp0, 1e-10));
		return dist(rng);
	}
	else if (family == "binomial")
	{
		mu = std::clamp(mu, 1e-10, 1.0 - 1e-10);
		std::bernoulli_distribution dist(mu);
		return dist(rng) ? 1.0 : 0.0;
	}
	else if (family == "poisson")
	{
		mu = std::max(mu, 1e-10);
		std::poisson_distribution<int> dist(mu);
		return (double)dist(rng);
	}
	else if (family == "negbin")
	{
		mu = std::max(mu, 1e-10);
		double shape = std::max(disp0, 1e-10);
		double scale = mu / shape;
		std::gamma_distribution<double> gamma_dist(shape, scale);
		double g = gamma_dist(rng);
		std::poisson_distribution<int> pois_dist(std::max(g, 1e-10));
		return (double)pois_dist(rng);
	}
	else if (family == "beta")
	{
		mu = std::clamp(mu, 1e-10, 1.0 - 1e-10);
		double phi = std::max(disp0, 1e-10);
		double a = mu * phi;
		double b = (1.0 - mu) * phi;
		std::gamma_distribution<double> g1(a, 1.0), g2(b, 1.0);
		double v1 = g1(rng), v2 = g2(rng);
		return std::clamp(v1 / (v1 + v2), 1e-10, 1.0 - 1e-10);
	}
	else if (family == "student")
	{
		double sigma_val = std::max(disp0, 1e-10);
		double nu_val = std::max(disp1, 1.01);
		std::student_t_distribution<double> dist(nu_val);
		return mu + sigma_val * dist(rng);
	}
	return mu;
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
};


// =====================================================================
// Random effects redrawn in the simulations
// =====================================================================

// One grouping factor of a (... | g) term, or one random-effect smooth s(g, bs = "re"), whose coefficients are
// drawn afresh for every simulation: b_j = L z_j, z_j ~ N(0, I), for every level j.
struct GroupChol
{
	intptr_t nterms = 1;
	intptr_t nlevels = 0;
	Eigen::MatrixXd L;                        // nterms × nterms Cholesky factor
	const intptr_t *indices = nullptr;        // per-obs level index [0, nlevels)
	const double *Z_design = nullptr;         // n × nterms, row-major
	intptr_t offset = 0;                      // position of the group's draws in a simulation's vector of draws
	std::vector<intptr_t> own_indices;        // storage for random-effect smooths
	std::vector<double> own_Z;
};

static bool is_re_smooth(const Model::SmoothResult &sm)
{
	return sm.basis == "re" || sm.basis_data.type == "re";
}

static const char *refit_message =
	"Residual diagnostics are not available for this model. "
	"The random-effects design info needed for unconditional "
	"simulation is missing — this typically indicates the "
	"model was loaded from a save file written before this "
	"information was serialised. Please refit the model to "
	"enable residual diagnostics.";


// =====================================================================
// Simulation engine
// =====================================================================

static ScaledResidualResult compute_simulation(const Model &m, const ScaledResidualOptions &opt)
{
	const intptr_t n = m.nobs;
	const int NSIM = opt.nsim;

	// ── Determine simulation mode ───────────────────────────────────
	//
	// Random effects are simulated unconditionally: they are re-drawn for
	// every simulated data set (see the header). For (... | g) terms this
	// needs the random-effects design (Z_design, indices, cov_chol) that is
	// populated at fit time and saved with the model; for random-effect
	// smooths s(g, bs = "re"), the columns of the smooth in X and its
	// smoothing parameter. If they are missing (a model loaded from a file
	// written before they were saved), the residuals are refused rather than
	// computed by another kind of simulation, and the user is asked to refit.

	bool use_unconditional = false;
	if (m.has_random_effects() && !m.beta.empty() && !m.fitted.empty())
	{
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			const auto &re = m.random_effects[g];
			if (re.indices.empty() || re.Z_design.empty() || re.cov_chol.empty()
			    || re.conditional_modes.empty()) {
				throw std::runtime_error(refit_message);
			}
		}
		use_unconditional = true;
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
	const bool unconditional = use_unconditional || redraw_smooths;

	// ── Fixed-effects linear predictor and Cholesky factors ─────────
	std::vector<double> eta_fixed;   // Xβ̂ + offset on the link scale (no random effects)
	std::vector<GroupChol> group_chols;

	if (use_unconditional)
	{
		// η_fixed = Xβ̂ (includes fixed effects + smooth basis, but NOT random effects).
		eta_fixed.resize(n);

		if (!m.X.empty())
		{
			// Standard path (freshly-fit model): compute η_fixed = X β̂ + offset
			// directly from the design matrix.
			intptr_t p = m.beta.size();
			// Sanity: X column count must match β length. If not (shouldn't happen
			// for freshly fitted models), fall back to nfixed.
			if (m.X.ndim() == 2 && m.X.ncol() != p)
				p = m.nfixed;
			Eigen::Map<const Eigen::MatrixXd> Xm(m.X.data(), n, p);
			Eigen::Map<const Eigen::VectorXd> bm(m.beta.data(), p);
			Eigen::VectorXd Xb = Xm * bm;
			for (intptr_t i = 0; i < n; i++)
			{
				eta_fixed[i] = Xb[i];
				if (!m.offset.empty()) eta_fixed[i] += m.offset[i];
			}
		}
		else
		{
			// Reload path: X is not serialised, so reconstruct η_fixed from the
			// saved fitted values minus the BLUP contribution:
			//   η_full     = link(fitted)            (fitted = linkinv(Xβ + offset + Zu_BLUP))
			//   η_fixed    = η_full − Z·u_BLUP      (= Xβ + offset; offset already in fitted)
			for (intptr_t i = 0; i < n; i++)
			{
				double eta_full_i = link_fn(m.fitted[i], m.family);
				double Zu_BLUP_i = 0.0;
				for (intptr_t g = 0; g < m.random_effects.size(); g++)
				{
					const auto &re = m.random_effects[g];
					intptr_t j = re.indices[i];  // 0-based level index
					for (intptr_t t = 0; t < re.nterms; t++)
					{
						double z = re.Z_design[i * re.nterms + t];
						double b = re.conditional_modes.data()[j * re.nterms + t];
						Zu_BLUP_i += z * b;
					}
				}
				eta_fixed[i] = eta_full_i - Zu_BLUP_i;
			}
		}

		// Unpack Cholesky factors from each RE group's cov_chol (packed lower triangle).
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			const auto &re = m.random_effects[g];
			GroupChol gc;
			gc.nterms = re.nterms;
			gc.nlevels = re.nlevels;
			gc.L = Eigen::MatrixXd::Zero(re.nterms, re.nterms);
			intptr_t idx = 0;  // 0-based into data()
			for (intptr_t r = 0; r < re.nterms; r++) {
				for (intptr_t c = 0; c <= r; c++) {
					gc.L(r, c) = re.cov_chol.data()[idx];
					idx++;
				}
			}
			gc.indices = re.indices.data();
			gc.Z_design = re.Z_design.data();
			group_chols.push_back(std::move(gc));
		}
	}
	else if (redraw_smooths)
	{
		// Random-effect smooths: η_fixed = Xβ̂ + offset without the columns of
		// the s(g, bs = "re") terms. Each such term has an identity penalty
		// with smoothing parameter λ (S_scale = 1), so its coefficients have
		// the prior N(0, scale/λ) that the fitter's Bayesian covariance
		// implies (Vp = scale (X'WX + S_λ)⁻¹: scale = σ̂² for Gaussian fits,
		// 1 for the others, whose dispersion parameters are in the
		// likelihood): the variance of the random effect, as mgcv's
		// gam.vcomp gives it. Its basis is an indicator (or a numeric
		// by-variable) of the level: one non-zero column per row.
		eta_fixed.resize(n);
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
			eta_fixed[i] = e;
		}
		const double scale = (m.family == "gaussian") ? m.rse * m.rse : 1.0;
		for (intptr_t t : re_smooths)
		{
			const auto &sm = m.smooth_terms[t];
			const double log10_lambda = m.smooth_log_lambda[m.smooth_lambda_offset(t)];
			const double variance = scale / std::pow(10.0, log10_lambda);
			GroupChol gc;
			gc.nterms = 1;
			gc.nlevels = sm.col_count;
			gc.L = Eigen::MatrixXd::Constant(1, 1, std::sqrt(std::max(variance, 0.0)));
			gc.own_indices.assign((size_t) n, 0);
			gc.own_Z.assign((size_t) n, 0.0);
			for (intptr_t i = 0; i < n; i++)
			{
				for (intptr_t j = 0; j < sm.col_count; j++)
				{
					double v = X[(sm.col_start + j) * n + i];
					if (v != 0) { gc.own_indices[(size_t) i] = j; gc.own_Z[(size_t) i] = v; break; }
				}
			}
			group_chols.push_back(std::move(gc));
		}
		for (auto &gc : group_chols)
		{
			gc.indices = gc.own_indices.data();
			gc.Z_design = gc.own_Z.data();
		}
	}

	intptr_t n_draws = 0;   // random-effect coefficients drawn per simulation
	for (auto &gc : group_chols) { gc.offset = n_draws; n_draws += gc.nlevels * gc.nterms; }

	// ── Reference of the dispersion test, fixed-effects predictions ──
	//
	// DHARMa's spread statistic, var(y - fitted) / expectedVar, uses the
	// MARGINAL fit as the reference (predict(re.form = ~0) in DHARMa's
	// getFitted.default), NOT the conditional fit Xβ̂ + Zb̂.  Using the
	// conditional fit introduces a degrees-of-freedom bias: var(y_obs - (Xβ̂+Zb̂))
	// is systematically smaller than σ² because the BLUPs absorb part of the
	// residual noise (the familiar (n - edf)/(n - 1) shrinkage of sample
	// residual variance).  The marginal reference avoids this because it
	// does not subtract any quantity that was fitted to y:
	//
	//   var(y_obs - Xβ̂)     ≈ var(Zu_true) + σ²   (no dof bias)
	//   var(sim_k  - Xβ̂)    ≈ var(Zu) + σ²       (unconditional simulation)
	//
	// Both match ≈ 1 under a correctly specified model. The same holds for
	// random-effect smooths, which are simulated unconditionally too: their
	// reference leaves them out.
	//
	// Implementation note: for non-identity links, linkinv(Xβ̂) is not the true
	// marginal mean (Jensen's inequality); DHARMa uses the same approximation,
	// so we match their convention for consistency.
	//
	// The same values (response scale) are the fixed-effects predictions,
	// whose ranks are the x axis of the plot against the predictions (as
	// DHARMa's, predict(type = "response", re.form = ~0)). For models without
	// random effects that axis keeps the fitted values.

	std::vector<double> fitted_marginal(n);
	if (unconditional)
	{
		for (intptr_t i = 0; i < n; i++)
			fitted_marginal[i] = linkinv_fn(eta_fixed[i], m.family);
	}
	else if (!m.X.empty() && !m.beta.empty())
	{
		// Fixed-effects model with X available: standard X·β + offset path.
		intptr_t p = m.beta.size();
		if (m.X.ndim() == 2 && m.X.ncol() != p) p = m.nfixed;
		Eigen::Map<const Eigen::MatrixXd> Xm(m.X.data(), n, p);
		Eigen::Map<const Eigen::VectorXd> bm(m.beta.data(), p);
		Eigen::VectorXd Xb = Xm * bm;
		for (intptr_t i = 0; i < n; i++) {
			double eta_i = Xb[i];
			if (!m.offset.empty()) eta_i += m.offset[i];
			fitted_marginal[i] = linkinv_fn(eta_i, m.family);
		}
	}
	else
	{
		// Fixed-effects model loaded from disk: m.fitted = linkinv(X·β + offset)
		// already.
		for (intptr_t i = 0; i < n; i++)
			fitted_marginal[i] = m.fitted[i];
	}

	ScaledResidualResult result;
	result.nsim = NSIM;
	result.seed = opt.seed;
	result.random_effects_redrawn = unconditional;
	result.residuals.resize(n);
	result.fixed_predictions.resize(n);
	for (intptr_t i = 0; i < n; i++)
		result.fixed_predictions[i] = unconditional ? fitted_marginal[i] : m.fitted[i];

	// ── Dispersion parameters ───────────────────────────────────────
	double disp0 = 0, disp1 = 0;
	if (m.family == "gaussian")       disp0 = std::max(m.rse, 1e-10);
	else if (m.family == "negbin")    disp0 = std::max(m.theta, 1e-10);
	else if (m.family == "beta")      disp0 = std::max(m.phi, 1e-10);
	else if (m.family == "student") {
		disp0 = std::max(m.sigma, 1e-10);
		disp1 = std::max(m.nu, 1.01);
	}

	// Mean of observation i in a simulation whose random-effect draws are b.
	auto mean_of = [&](intptr_t i, const double *b) -> double {
		if (!unconditional) return m.fitted[i];
		// η_i = Xβ̂_i + Σ_g z_{g,i}' b_{g,level(i)}
		double eta_i = eta_fixed[i];
		for (const auto &gc : group_chols)
		{
			intptr_t j = gc.indices[i];
			const double *bg = b + gc.offset;
			if (gc.nterms == 1)
			{
				double z_val = gc.Z_design[i];
				eta_i += z_val * bg[j];
			}
			else
			{
				for (intptr_t t = 0; t < gc.nterms; t++)
				{
					double z_val = gc.Z_design[i * gc.nterms + t];
					eta_i += z_val * bg[j * gc.nterms + t];
				}
			}
		}
		return linkinv_fn(eta_i, m.family);
	};

	// ── Blocks of observations ──────────────────────────────────────
	//
	// The simulated responses are drawn simulation by simulation, in the
	// order that defines the residuals (one generator, seed opt.seed: for
	// each simulation the random effects, then observations 1..n). Ranking
	// needs them observation by observation, so they are kept for one block
	// of B observations at a time (B × m values). Pass 1 draws everything
	// once: it keeps the first block, the dispersion statistic of each
	// simulated vector, the random-effect draws of each simulation and the
	// state of the generator of each simulation at the start of the second
	// block. Pass 2 ranks block by block, drawing the values of the later
	// blocks again from those states (same generator, same draws).
	const size_t block_bytes = size_t(32) << 20;
	intptr_t B = std::max<intptr_t>(1, intptr_t(block_bytes / (sizeof(double) * (size_t) NSIM)));
	if (opt.keep_simulations || B >= n) B = n;
	const bool multi = B < n;

	std::vector<double> buf((size_t) B * (size_t) NSIM);       // buf[(i - i0) * m + s]
	std::vector<std::mt19937> live;                            // generator of simulation s at the start of the next block
	std::vector<double> draws;                                 // random-effect draws, simulation s at s * n_draws
	if (multi) {
		live.resize((size_t) NSIM);
		draws.resize((size_t) NSIM * (size_t) n_draws);
	}

	std::vector<double> T_sim_unnorm((size_t) NSIM);
	std::vector<double> col((size_t) n);
	double sim_min = INFINITY, sim_max = -INFINITY;

	// ── Pass 1: simulation loop ─────────────────────────────────────
	std::mt19937 rng(opt.seed);
	std::normal_distribution<double> std_normal(0.0, 1.0);
	std::vector<double> b_s((size_t) n_draws);

	for (int s = 0; s < NSIM; s++)
	{
		// For unconditional simulation: draw fresh random effects for each group.
		// b_g ~ N(0, L_g L_g') for each level j of each group g.
		for (auto &gc : group_chols)
		{
			double *bg = b_s.data() + gc.offset;
			for (intptr_t j = 0; j < gc.nlevels; j++)
			{
				// Draw z ~ N(0, I), then b_j = L * z.
				if (gc.nterms == 1)
				{
					bg[j] = gc.L(0, 0) * std_normal(rng);
				}
				else
				{
					Eigen::VectorXd z(gc.nterms);
					for (intptr_t t = 0; t < gc.nterms; t++)
						z[t] = std_normal(rng);
					Eigen::VectorXd b_j = gc.L * z;
					for (intptr_t t = 0; t < gc.nterms; t++)
						bg[j * gc.nterms + t] = b_j[t];
				}
			}
		}
		if (multi && n_draws > 0)
			std::copy(b_s.begin(), b_s.end(), draws.begin() + (ptrdiff_t) s * n_draws);

		for (intptr_t i = 0; i < n; i++)
		{
			if (multi && i == B) live[(size_t) s] = rng;
			double v = simulate_one(mean_of(i, b_s.data()), m.family, disp0, disp1, rng);
			col[(size_t) i] = v;
			if (i < B) buf[(size_t) i * NSIM + s] = v;
		}

		// Dispersion statistic of simulated vector s (DHARMa's spread, unnormalised).
		double s_sum = 0;
		for (intptr_t i = 0; i < n; i++)
			s_sum += (col[(size_t) i] - fitted_marginal[i]);
		double s_mean = s_sum / double(n);
		double s_ss = 0;
		for (intptr_t i = 0; i < n; i++) {
			double d = (col[(size_t) i] - fitted_marginal[i]) - s_mean;
			s_ss += d * d;
			sim_min = std::min(sim_min, col[(size_t) i]);
			sim_max = std::max(sim_max, col[(size_t) i]);
		}
		T_sim_unnorm[(size_t) s] = s_ss / double(n - 1);
	}

	if (opt.keep_simulations) result.simulations = buf;

	// ── Pass 2: rank, block by block ────────────────────────────────
	//
	// Observed vector: the residual of observation i is the rank of y_i
	// among its m simulations (DHARMa getQuantile, method = "PIT"), the
	// jitter of tied residuals drawn from the same generator after the
	// simulations, observation by observation.
	// Simulated vector s: the rank of its value among the m - 1 other
	// simulations and y_i, the same rule, the jitter drawn from a second
	// generator.
	const GridScorer scorer(NSIM);
	const size_t G = (size_t) NSIM + 1;
	std::vector<uint32_t> on_sim((size_t) NSIM * G, 0), between_sim((size_t) NSIM * G, 0);
	std::vector<uint32_t> on_obs(G, 0), between_obs(G, 0);
	std::vector<int> out_sim((size_t) NSIM, 0);
	int n_outliers = 0;

	std::uniform_real_distribution<double> unif01(0.0, 1.0);
	std::seed_seq ref_seed{ opt.seed, 0x5ca1ed5u };
	std::mt19937 rng_ref(ref_seed);
	ValueSorter sorter(NSIM);
	std::vector<double> Fn((size_t) n + 1);
	for (intptr_t F = 0; F <= n; F++) Fn[(size_t) F] = double(F) / n;

	for (intptr_t i0 = 0; i0 < n; i0 += B)
	{
		const intptr_t i1 = std::min(n, i0 + B);
		if (i0 > 0)
		{
			for (int s = 0; s < NSIM; s++)
			{
				std::mt19937 &g = live[(size_t) s];
				const double *b = draws.data() + (ptrdiff_t) s * n_draws;
				for (intptr_t i = i0; i < i1; i++)
					buf[(size_t)(i - i0) * NSIM + s] = simulate_one(mean_of(i, b), m.family, disp0, disp1, g);
			}
		}

		for (intptr_t i = i0; i < i1; i++)
		{
			const double *c = buf.data() + (size_t)(i - i0) * NSIM;
			const double y_obs = m.y[i];

			// Observed residual.
			int count_below = 0;
			int count_equal = 0;
			for (int s = 0; s < NSIM; s++)
			{
				double y_s = c[s];
				if (y_s < y_obs)
					count_below++;
				else if (y_s == y_obs)
					count_equal++;
			}
			// DHARMa getQuantile (method = "PIT") convention: randomize only
			// when ties exist for this observation (count_equal > 0).
			// lower        = count_below / NSIM
			// lowerOrEqual = (count_below + count_equal) / NSIM
			// if ties: scaled residual ~ U(lower, lowerOrEqual); else = lower.
			double pit;
			if (count_equal > 0) {
				double jitter = unif01(rng);
				pit = (double(count_below) + jitter * double(count_equal)) / double(NSIM);
			} else {
				pit = double(count_below) / double(NSIM);
			}
			pit = std::clamp(pit, 1e-10, 1.0 - 1e-10);
			result.residuals[i] = pit;
			bool on_grid = true;
			int k = (count_equal > 0) ? scorer.cell(pit, on_grid) : count_below;
			(on_grid ? on_obs : between_obs)[(size_t) k]++;
			if (scorer.is_outlier(pit)) n_outliers++;

			// Residuals of the simulated vectors at observation i.
			const auto &sorted = sorter.sort(c, NSIM);
			for (int a = 0; a < NSIM; )
			{
				const uint64_t key = sorted[(size_t) a].first;
				const double v = c[sorted[(size_t) a].second];
				int b = a + 1;
				while (b < NSIM && sorted[(size_t) b].first == key) b++;
				const int below = a + (y_obs < v ? 1 : 0);
				const int equal = (b - a - 1) + (y_obs == v ? 1 : 0);
				for (int t = a; t < b; t++)
				{
					const int s = sorted[(size_t) t].second;
					double r;
					int ks = below;
					on_grid = true;
					if (equal > 0) {
						double jitter = unif01(rng_ref);
						r = (double(below) + jitter * double(equal)) / double(NSIM);
						r = std::clamp(r, 1e-10, 1.0 - 1e-10);
						ks = scorer.cell(r, on_grid);
					} else {
						r = std::clamp(double(below) / double(NSIM), 1e-10, 1.0 - 1e-10);
					}
					(on_grid ? on_sim : between_sim)[(size_t) s * G + (size_t) ks]++;
					if (scorer.is_outlier(r)) out_sim[(size_t) s]++;
				}
				a = b;
			}
		}
	}

	// ── Monte Carlo tests ───────────────────────────────────────────
	result.ks_statistic = scorer.distance(on_obs.data(), between_obs.data(), Fn);
	result.ks_reference.resize((size_t) NSIM);
	int ks_ge = 0;
	for (int s = 0; s < NSIM; s++)
	{
		double d = scorer.distance(on_sim.data() + (size_t) s * G, between_sim.data() + (size_t) s * G, Fn);
		result.ks_reference[(size_t) s] = d;
		if (d >= result.ks_statistic) ks_ge++;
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
	double obs_sum = 0;
	for (intptr_t i = 0; i < n; i++) obs_sum += (m.y[i] - fitted_marginal[i]);
	double obs_mean = obs_sum / double(n);
	double obs_ss = 0;
	for (intptr_t i = 0; i < n; i++) {
		double d = (m.y[i] - fitted_marginal[i]) - obs_mean;
		obs_ss += d * d;
	}
	double T_obs_unnorm = n > 1 ? obs_ss / double(n - 1) : 0.0;
	auto [disp_ratio, disp_p] = dharma_dispersion_test(T_obs_unnorm, T_sim_unnorm, !(sim_min < sim_max), n);
	result.dispersion_ratio = disp_ratio;
	result.dispersion_pvalue = disp_p;

	return result;
}

} // anonymous namespace


// =====================================================================
// Public API
// =====================================================================

ScaledResidualResult compute_scaled_residuals(const Model &m, const ScaledResidualOptions &options)
{
	if (m.nobs == 0 || m.y.empty() || m.fitted.empty())
		throw std::runtime_error("Model has no data for scaled residual computation.");
	if (options.nsim < 2 || options.nsim > 5000)
		throw std::runtime_error("The number of simulations of the scaled residuals must be between 2 and 5000.");

	// Bayesian and frequentist models share the same DHARMa-style residual
	// diagnostics (Bayesian fits are simulated at the posterior mean).
	return compute_simulation(m, options);
}

ScaledResidualResult compute_scaled_residuals(const Model &m)
{
	return compute_scaled_residuals(m, ScaledResidualOptions());
}

} // namespace phonometrica::stats
