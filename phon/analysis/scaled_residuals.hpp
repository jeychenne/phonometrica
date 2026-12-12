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
 * Purpose: DHARMa-style scaled residuals for model diagnostics.                                                       *
 *                                                                                                                     *
 * Residuals (as DHARMa 0.4.7, simulateResiduals with method = "PIT", refit = FALSE):                                  *
 *   - m response vectors (default 1000, seed 42) are simulated from the fitted model at the estimates.                *
 *   - Random effects are simulated UNCONDITIONALLY: for (... | g) terms and for random-effect smooths                 *
 *     s(g, bs = "re") alike, the coefficients of every level are drawn afresh for every simulation, from              *
 *     N(0, Sigma-hat) for (... | g) terms and from N(0, scale / lambda) for s(g, bs = "re") (the variance its         *
 *     smoothing parameter implies: scale = residual variance for Gaussian fits, 1 otherwise). This is DHARMa's        *
 *     simulateREs = "unconditional" (the default of DHARMa 0.4.x with lme4 and glmmTMB; DHARMa >= 0.5.0               *
 *     defaults to conditional simulation). The random-effects design must be stored with the model; when it is        *
 *     missing (a file saved by an earlier version) the residuals are refused and the user is asked to refit.          *
 *   - The residual of observation i is the proportion of its m simulations below y_i; when some simulations           *
 *     equal y_i, a value drawn uniformly between the proportion below and the proportion below or equal               *
 *     (randomised PIT, driven by ties, not by the family). Residuals of continuous responses therefore lie on         *
 *     the grid 0, 1/m, ..., 1.                                                                                        *
 *                                                                                                                     *
 * Under a correct model each residual is approximately uniform on (0, 1), but the residuals are NOT n independent     *
 * uniforms: they share the estimation error, and with unconditional simulation the residuals of one group share       *
 * its random effect (positively correlated, by about the intraclass correlation). Tests that assume independence      *
 * (Kolmogorov's distribution, the binomial distribution of the outlier count) are then wrong in either direction:     *
 * conservative with estimated parameters, anti-conservative for mixed models with large groups. The two tests         *
 * below are therefore referred to their distribution over the simulated data sets themselves (Monte Carlo tests).     *
 *                                                                                                                     *
 * Construction of the Monte Carlo tests. Call V_0 = y the observed vector and V_1, ..., V_m the simulated ones.       *
 * Every vector V_k is scored in exactly the same way:                                                                 *
 *   - its residuals are the ranks of V_k[i] among the m other vectors at observation i (for the observed vector:      *
 *     the m simulations, as above; for a simulated vector: the m - 1 other simulations AND the observed value),       *
 *     with the same tie rule, an independent uniform draw for every tied residual, and the same clamping;             *
 *     every vector is thus ranked against m values and its residuals lie on the same grid k/m;                        *
 *   - T_k = the Kolmogorov-Smirnov distance of its residuals from the uniform distribution, evaluated at the m + 1    *
 *     points k/m: D = max over k of max(F(k/m) - k/m, k/m - F(k/m-)), F the empirical distribution function of the    *
 *     residuals. For residuals on the grid (continuous responses) this is exactly the statistic of R's ks.test;       *
 *     randomised residuals lie between grid points, and D can then be smaller than ks.test's by at most about 1/m;    *
 *   - O_k = the number of residuals below 1/(m + 1) or above m/(m + 1) (DHARMa's outliers).                           *
 * If y were drawn from the fitted model, the m + 1 vectors would be independent and identically distributed, and      *
 * each statistic is the same symmetric function of one vector and of the multiset of the others (plus independent     *
 * jitter): T_0, ..., T_m and O_0, ..., O_m are then exchangeable, whatever the dependence between the observations    *
 * of one vector (shared random effects), the discreteness of the response or the grid of the residuals. Hence the     *
 * Monte Carlo p-values                                                                                                *
 *     uniformity: p = (1 + #{s >= 1 : T_s >= T_0}) / (m + 1)                                                          *
 *     outliers:   p = (1 + #{s >= 1 : f(O_s) <= f(O_0)}) / (m + 1), f(c) = #{k : O_k = c} over the m + 1              *
 *                 vectors: the two-sided rule of R's binom.test (the counts no more frequent than the observed        *
 *                 one) applied to the simulated distribution of the count; f is a symmetric function of the           *
 *                 m + 1 counts, so the argument holds for it as for T                                                 *
 * satisfy P(p <= alpha) <= alpha (ties among the statistics are counted against the observed vector, which is         *
 * conservative). The observed data were used to estimate the parameters, so under a correct model y fits the          *
 * estimates better than the simulations do and both tests are conservative (often far below their level); no refit    *
 * is done. The direction of the outlier test is "more" when p_more = (1 + #{O_s >= O_0}) / (m + 1) is below           *
 * p_fewer = (1 + #{O_s <= O_0}) / (m + 1), "fewer" when p_fewer is below p_more.                                      *
 * The classical p-values (Kolmogorov's limit distribution of the statistic of ks.test, R's two-sided binom.test of    *
 * the outlier count against 2/(m + 1)) are kept in the result for comparison only.                                    *
 *                                                                                                                     *
 * Dispersion test (unchanged): DHARMa's testDispersion(type = "DHARMa", refit = FALSE): the variance of y minus the   *
 * fixed-effects prediction against its distribution over the simulated vectors.                                       *
 *                                                                                                                     *
 * Memory: the simulated responses are generated simulation by simulation (the order of the draws that defines the     *
 * residuals), and ranked observation by observation in blocks: one generator state per simulation is kept and the     *
 * blocks after the first are drawn again from those states. Memory is O(n + m^2 + m q + block), q the number of       *
 * random-effect coefficients, not O(n m).                                                                             *
 *                                                                                                                     *
 * Family support: "binomial" is assumed to be Bernoulli (n_trials = 1).                                               *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   - Dunn, P.K. & Smyth, G.K. (1996). Randomized quantile residuals. JCGS 5(3), 236-244.                             *
 *   - Hartig, F. et al. DHARMa: Residual Diagnostics for Hierarchical (Multi-Level / Mixed) Regression Models.        *
 *   - Davison, A.C. & Hinkley, D.V. (1997). Bootstrap Methods and their Application, ch. 4 (Monte Carlo tests).       *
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

#ifndef PHONOMETRICA_SCALED_RESIDUALS_HPP
#define PHONOMETRICA_SCALED_RESIDUALS_HPP

#include <vector>
#include <phon/array.hpp>
#include <phon/analysis/model.hpp>

namespace phonometrica::stats {

struct ScaledResidualOptions
{
	int nsim = 1000;              // number of simulated data sets m (2 to 5000)
	unsigned int seed = 42;       // seed of the simulations
	bool keep_simulations = false; // return the n x m simulated responses (tests; memory n x m)
};

struct ScaledResidualResult
{
	// Scaled residuals in (0, 1), one per observation of the fit.
	Array<double> residuals;

	// Fixed-effects prediction of each observation on the response scale: the inverse link of X beta + offset,
	// without the random effects ((... | g) terms and s(g, bs = "re") smooths), which are redrawn in the
	// simulations. For models without random effects, the fitted values. The x axis of the plot of the scaled
	// residuals against the predictions is the rank of these values (as DHARMa's).
	Array<double> fixed_predictions;

	// True when the model has random effects that were simulated unconditionally (fixed_predictions then leave
	// them out); false when fixed_predictions are the fitted values.
	bool random_effects_redrawn = false;

	int nsim = 0;
	unsigned int seed = 0;

	// Uniformity: Kolmogorov-Smirnov distance of the residuals from U(0, 1), evaluated at the points k/m (see the
	// header), and its Monte Carlo p-value among the simulated data sets.
	double ks_statistic = 0;
	double ks_pvalue = 1;

	// For comparison only: the statistic of R's ks.test(residuals, "punif") and its asymptotic Kolmogorov p-value,
	// which assumes independent residuals and known parameters (what this function reported before).
	double ks_statistic_classical = 0;
	double ks_pvalue_classical = 1;

	// DHARMa simulation-based dispersion test.
	// ratio = var(y_obs - fitted) / mean_k[var(y_sim_k - fitted)], fitted = fixed_predictions for models with
	// random effects, X beta + offset otherwise. The p-value is DHARMa's two-sided Monte Carlo p-value.
	double dispersion_ratio = 1;
	double dispersion_pvalue = 1;

	// Outliers: residuals below 1/(m + 1) or above m/(m + 1). Two-sided Monte Carlo p-value among the simulated data
	// sets (the counts no more frequent than the observed one, as binom.test; see the header); outliers_expected is
	// their mean number in the simulated data sets; outlier_direction is +1 when the count lies in the upper tail of
	// that distribution (more than expected), -1 in the lower tail (fewer), 0 when the two tails are equal.
	int n_outliers = 0;
	double outlier_pvalue = 1;
	double outliers_expected = 0;
	int outlier_direction = 0;

	// For comparison only: R's binom.test(n_outliers, n, 2 / (m + 1)) two-sided p-value, which assumes independent
	// residuals and P(outlier) = 2/(m + 1) (not true for counts, nor for dependent residuals).
	double outlier_pvalue_binomial = 1;

	// The statistics of the m simulated data sets (the reference distributions of the two Monte Carlo tests).
	std::vector<double> ks_reference;
	std::vector<int> outlier_reference;

	// With keep_simulations: the simulated responses, observation by observation (simulations[i * nsim + s]).
	std::vector<double> simulations;
};

// Compute DHARMa-style simulation-based scaled residuals and their tests for a fitted model (frequentist or
// Bayesian: Bayesian fits are simulated at the posterior mean). Throws std::runtime_error when the residuals
// cannot be computed (no data, a random-effects design missing from an old file, invalid options).
ScaledResidualResult compute_scaled_residuals(const Model &m, const ScaledResidualOptions &options);
ScaledResidualResult compute_scaled_residuals(const Model &m);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_SCALED_RESIDUALS_HPP
