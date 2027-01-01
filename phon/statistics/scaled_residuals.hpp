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
 * The AR(1) transform applied to the residuals of AR(1) GAMs is adapted from the R package mgcv, version 1.9-3        *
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
 * Purpose: simulation-based scaled (quantile) residuals and their tests; the residuals and the dispersion test after  *
 * DHARMa (code adapted from version 0.4.7), the uniformity and outlier tests Monte Carlo tests of Phonometrica's own. *
 *                                                                                                                     *
 * Residuals (as DHARMa's simulateResiduals with method = "PIT", refit = FALSE):                                       *
 *   - m response vectors (default 1000; seed 42 by default; both can be set, see ScaledResidualOptions) are simulated *
 *     from the fitted model at the estimates; for a Bayesian fit at the posterior mean, so that no posterior          *
 *     uncertainty enters the simulations.                                                                             *
 *   - Random effects ((... | g) terms, random-effect smooths s(g, bs = "re"), random smooths s(x, g, bs = "fs")):     *
 *     CONDITIONAL simulation by default. They are kept at their estimates, and the responses are simulated around the *
 *     fitted values. This is the default of DHARMa 0.5.0 and later, chosen there for the power of the tests. Before   *
 *     26/12/2026 Phonometrica only had unconditional simulation, the default of DHARMa 0.4.7, whose tests almost      *
 *     never detect a wrong response distribution in a mixed model: the variance between the levels hides it           *
 *     (overdispersed counts, 20 speakers x 20 tokens, 300 data sets: the dispersion test rejected 3 % of the models,  *
 *     against 99 % with conditional simulation).                                                                      *
 *   - UNCONDITIONAL simulation on request (ScaledResidualOptions::redraw_random_effects): the coefficients of every   *
 *     level are drawn afresh for every simulation, from N(0, Sigma-hat) for (... | g) terms and from the distribution *
 *     that its smoothing parameters imply for a smooth (N(0, scale / lambda) for s(g, bs = "re"), scale = residual    *
 *     variance for Gaussian fits, 1 otherwise). It also tests the distribution of the random effects. For (... | g)   *
 *     terms this is what DHARMa obtains from the simulate() methods of lme4 and glmmTMB (simulateREs =                *
 *     "unconditional"; DHARMa has no samplers of its own); for the smooths it is Phonometrica's extension: for a gam  *
 *     DHARMa conditions on the fitted smooths.                                                                        *
 *   - Both need the random-effects design, stored with the model; when it is missing (a file saved by an earlier      *
 *     version) the residuals are refused and the user is asked to refit.                                              *
 *   - The residual of observation i is the proportion of its m simulations below y_i. When some simulations equal     *
 *     y_i, it is drawn uniformly between the proportion below and the proportion below or equal (randomised PIT).     *
 *     The rule is driven by ties, not by the family: ties occur for counts and 0/1 responses, practically never for   *
 *     continuous ones (a simulated value does not equal an observed value, however the observations were rounded).    *
 *     The interval is the whole simulated probability of the observed value: for a 0/1 response, most of (0, 1).      *
 *     Residuals of continuous responses lie on the grid 0, 1/m, ..., 1. All residuals are clamped to                  *
 *     [1e-10, 1 - 1e-10].                                                                                             *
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
 * conservative; the K-S statistics are compared exactly, as the integers n m T, so that every tie is counted). The    *
 * observed data were used to estimate the parameters, so under a correct model y fits the                             *
 * estimates better than the simulations do and both tests are conservative (often far below their level); no refit    *
 * is done. The direction of the outlier test is "more" when p_more = (1 + #{O_s >= O_0}) / (m + 1) is below           *
 * p_fewer = (1 + #{O_s <= O_0}) / (m + 1), "fewer" when p_fewer is below p_more.                                      *
 * The classical p-values (Kolmogorov's limit distribution of the statistic of ks.test, R's two-sided binom.test of    *
 * the outlier count against 2/(m + 1)) are kept in the result for comparison only.                                    *
 *                                                                                                                     *
 * Dispersion test, after DHARMa's testDispersion(type = "DHARMa", refit = FALSE). The statistic is the variance of    *
 * the raw residuals y - r, divided by its mean over the simulated vectors (var(y*_s - r)); the p-value is 2 min(P(T_s *
 * >= T_0), P(T_s <= T_0)) over the simulated vectors. The reference r is the mean around which the responses are      *
 * simulated: the fitted values, or the fixed-effects predictions when the random effects are redrawn. With            *
 * conditional simulation this departs from DHARMa, which keeps the fixed-effects predictions (0.5) or takes a value   *
 * halfway (0.6): the simulated responses contain the shrunken estimates of the random effects and the observed ones   *
 * the effects themselves, and around the fixed-effects predictions correct models look overdispersed (see             *
 * prepare_scaled_residuals). It is not a test of the scaled                                                           *
 * residuals. It can only detect over- or underdispersion for the Poisson family, whose variance is fixed by the mean. *
 * For the Gaussian, negative binomial, beta and Student t families the scale (sigma, theta, phi) is estimated from    *
 * the same residuals and absorbs any excess or lack of spread: in a Gaussian linear model var(y - X beta-hat) =       *
 * sigma-hat^2 (n - p) / (n - 1) exactly, whatever the data. For 0/1 responses the variance is fixed by the mean, so   *
 * var(y - r) carries no information about dispersion (a speaker effect of SD 1 left out of a logistic model is        *
 * rejected no more often than the correct model: 0.0 % of 500 data sets, fix batch 12). The ratio and p-value are     *
 * still returned for these families, with dispersion_informative = false, and no verdict should be drawn from them.   *
 * For the Poisson family the observed variance is corrected for the coefficients estimated from y: the reference r    *
 * was fitted to y, not to the simulated responses, so without a correction a correct Poisson model with few           *
 * observations per coefficient was reported as underdispersed (audit A8-F6). For a GLM without smooths or random      *
 * effects the factor is sum(mu) / (sum(mu) - sum(mu_i h_ii)), h the hat matrix of the fit; for a mixed model with     *
 * conditional simulation it is the same, with the hat matrix of the joint fit of the fixed and random effects         *
 * (joint_leverage); for a frequentist GAM without random-effect smooths, sum(mu) / sum(mu_i (1 - 2 h_i + g_i)) with   *
 * the penalised hat values (fix batch 15), and with random-effect smooths kept at their estimates a combination of    *
 * the two rules (prepare_scaled_residuals); otherwise (n - 1)/(n - p), p the coefficients that the simulations do not *
 * redraw. The uncorrected values are kept (dispersion_ratio_raw).                                                     *
 *                                                                                                                     *
 * AR(1) Gaussian GAMs (fix batch 15, audit A4 notes for A8). The simulated responses follow the fitted AR(1)          *
 * process, and the observed and simulated responses are both passed through the fit's transform, series by series     *
 * (first row unchanged, then (v_t - rho v_t-1) / sqrt(1 - rho^2), bam's AR.resid): the residuals are the PIT of the   *
 * normalized residuals, independent within a series under a correct model. Simulating independent responses (as       *
 * before) gave residuals with the right marginal distribution but a lag-1 correlation of about rho within a series,   *
 * and anti-conservative tests. The dispersion test uses the transformed responses and reference.                      *
 *                                                                                                                     *
 * Too many coefficients (audit A8-F14). The observed residuals come from a fit that absorbed p coefficients, the      *
 * simulated ones are not refitted: with many coefficients for the number of observations the observed residuals are   *
 * too concentrated around 0.5 and correct models are rejected too often. In simulations of correct models (fix batch  *
 * 12) the false rejections of the uniformity and outlier tests grew with p / sqrt(n), not with n / p: at most 2.7 %   *
 * with p / sqrt(n) <= 3, 16 to 89 % above 5.8 (Gaussian and Poisson; logistic models unaffected). The tests are       *
 * computed all the same, but flagged as not reliable when p / sqrt(n) > 3 (uniformity, outliers) or n / p < 5         *
 * (corrected Poisson dispersion); the interface then shows a note instead of a verdict. A refit for each simulated    *
 * data set would give valid p-values; it is not done.                                                                 *
 * With conditional simulation, the random effects are estimated coefficients too, which count in p for their          *
 * effective degrees of freedom (the sum of the hat values of the joint fit), and the limit of the uniformity and      *
 * outlier tests is 2.5, or 1.5 for 0/1 responses (see residual_test_reliable). A model with many levels and few       *
 * observations per level can exceed it; its tests are then reliable with unconditional simulation.                    *
 *                                                                                                                     *
 * Random numbers (sampling.hpp: samplers written out on std::mt19937_64, so that the draws do not depend on the C++   *
 * standard library; what is and is not guaranteed across platforms is stated there). Each stream is seeded from the   *
 * seed and its role (stream_key):                                                                                     *
 *   - the responses of observation i in simulations 1, ..., m: one stream per observation;                            *
 *   - the random-effect coefficients of simulation s: one stream per simulation;                                      *
 *   - the uniform draws of the tied residuals at observation i (the observed vector's first, then those of the        *
 *     simulated vectors in the order of their values): one stream per observation, seeded from the seed AND a hash    *
 *     of the observed response, so that different data sets analysed with the same seed receive independent draws.    *
 *     (With one stream for everything, observation i of every data set of the same size and family received the       *
 *     same draw, which made the outlier count of 0/1 responses far below its expectation over data sets.) Ties occur  *
 *     for counts and 0/1 responses, whose values have no unit: the residuals still do not depend on the unit of the   *
 *     response.                                                                                                       *
 * Every number thus depends on its observation, its simulation and the seed, not on the order of computation: the     *
 * observations are simulated and ranked in blocks, in parallel, and sums over observations are accumulated block by   *
 * block in a fixed order, so the result does not depend on the number of threads. The simulated vectors are           *
 * independent draws from the fitted model whatever the order in which their values are generated, so the              *
 * construction above holds unchanged.                                                                                 *
 *                                                                                                                     *
 * Memory: O(B m + m^2 + m q), B = 32 MB / (8 m) observations per block (4194 at m = 1000), q the number of            *
 * random-effect coefficients; not O(n m).                                                                             *
 *                                                                                                                     *
 * Family support: "binomial" is assumed to be Bernoulli (n_trials = 1).                                               *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   - Dunn, P. K. & Smyth, G. K. (1996). Randomized quantile residuals. JCGS 5(3), 236-244.                           *
 *   - Hartig, F. (2024). DHARMa: Residual Diagnostics for Hierarchical (Multi-Level / Mixed) Regression Models.       *
 *     R package version 0.4.7. https://CRAN.R-project.org/package=DHARMa                                              *
 *   - Davison, A. C. & Hinkley, D. V. (1997). Bootstrap Methods and their Application, ch. 4 (Monte Carlo tests).     *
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

#include <atomic>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <phon/array.hpp>
#include <phon/statistics/model.hpp>

namespace phonometrica::stats {

struct ScaledResidualOptions
{
	int nsim = 1000;               // number of simulated data sets m (2 to 5000)
	unsigned int seed = 42;        // seed of the simulations
	// Models with random effects ((... | g) terms, s(g, bs = "re") and s(x, g, bs = "fs") smooths). False (the default):
	// conditional simulation, around the fitted values, the estimated random effects being kept in every data set.
	// True: unconditional simulation, the random effects drawn afresh for every data set. No effect on other models.
	bool redraw_random_effects = false;
	bool keep_simulations = false; // return the n x m simulated responses (tests; memory n x m)
	int threads = 0;               // threads used (0: the number of processors, at most 8); no effect on the result
	// When set and true, the computation stops at the next block of observations and throws
	// ScaledResidualsCancelled (the interface sets it when the result is no longer wanted).
	const std::atomic<bool> *cancel = nullptr;
};

struct ScaledResidualsCancelled : std::runtime_error
{
	ScaledResidualsCancelled() : std::runtime_error("The computation of the scaled residuals was canceled.") { }
};

struct ScaledResidualResult
{
	// Scaled residuals in (0, 1), one per observation of the fit.
	Array<double> residuals;

	// Fixed-effects prediction of each observation on the response scale: the inverse link of X beta + offset,
	// without the random effects ((... | g) terms, s(g, bs = "re") and s(x, g, bs = "fs") smooths), whether they are
	// redrawn in the simulations or not. For models without random effects, the fitted values. The x axis of the plot of the scaled
	// residuals against the predictions is the rank of these values (as DHARMa's plot, but the average ranks are
	// divided by n + 1 where DHARMa divides them by the largest rank).
	Array<double> fixed_predictions;

	// True when the model has random effects: fixed_predictions leave them out. False when fixed_predictions are the
	// fitted values.
	bool has_random_effects = false;

	// True when the model has random effects and they were redrawn for every simulated data set (unconditional
	// simulation, ScaledResidualOptions::redraw_random_effects).
	bool random_effects_redrawn = false;

	int nsim = 0;
	unsigned int seed = 0;

	// Uniformity: Kolmogorov-Smirnov distance of the residuals from U(0, 1), evaluated at the points k/m (see the
	// header), and its Monte Carlo p-value among the simulated data sets.
	double ks_statistic = 0;
	double ks_pvalue = 1;

	// For comparison only: the statistic of R's ks.test(residuals, "punif") and its asymptotic Kolmogorov p-value,
	// which assumes independent residuals and known parameters.
	double ks_statistic_classical = 0;
	double ks_pvalue_classical = 1;

	// Simulation-based dispersion test after DHARMa's (see the header): ratio = var(y - r) / mean_s var(y*_s - r), and
	// its two-sided p-value among the simulated data sets. The reference r is the mean around which the responses are
	// simulated: the fitted values, or the fixed-effects predictions when the random effects are redrawn (with
	// conditional simulation this is not DHARMa's reference: see the header). Informative only for the
	// Poisson family (dispersion_informative): for the others the scale is estimated from the same residuals, or (0/1
	// responses) the variance is fixed by the mean, and the test cannot detect over- or underdispersion.
	//
	// For the Poisson family the observed variance is corrected for the coefficients estimated from the same data,
	// which make y - r less variable than the simulated responses (whose reference was not fitted to them): it is
	// multiplied by dispersion_correction (audit A8-F6). For a Poisson GLM without smooths or random effects the
	// correction is exact to first order, sum(mu) / (sum(mu) - sum(mu_i h_ii)), h the hat matrix of the fit
	// (h_ii = mu_i x_i' (X'WX)^-1 x_i, W = diag(mu)): E sum (y_i - mu-hat_i)^2 is about sum mu_i (1 - h_ii). For a
	// frequentist GAM without random-effect smooths or random smooths it is sum(mu) / sum mu_i (1 - 2 h_i + g_i), with
	// the penalised hat values h_i = mu_i x_i' Vp x_i and g_i = mu_i x_i' Vp X'WX Vp x_i (method "leverage" too). For a
	// mixed model with conditional simulation it is sum(mu) / sum mu_i (1 - h_i), h the hat values of the joint fit of
	// the fixed and random effects, and for a GAM with random-effect smooths or random smooths a combination of the two
	// (see the header; "leverage" too). For models whose random effects are redrawn, and Bayesian GAMs without random
	// effects, it is (n - 1)/(n - p), p = `coefficients`. Without it a correct Poisson model with few observations per
	// coefficient was reported as underdispersed. For the other families the ratio and p-value are uncorrected
	// (dispersion_correction 1). dispersion_ratio_raw and dispersion_pvalue_raw are uncorrected for every family.
	double dispersion_ratio = 1;
	double dispersion_pvalue = 1;
	double dispersion_ratio_raw = 1;
	double dispersion_pvalue_raw = 1;
	bool dispersion_informative = false;
	bool dispersion_corrected = false;
	double dispersion_correction = 1;
	std::string dispersion_correction_method;   // "leverage", "coefficients" or empty

	// Estimated coefficients that the simulations do not redraw: the fixed effects (all columns of X for a model
	// without smooths, the fixed-effects block for a mixed model); for a model with smooths, the parametric
	// columns plus the effective degrees of freedom of the smooths. Random effects ((... | g) terms, random-effect
	// smooths and random smooths) count for their effective degrees of freedom with conditional simulation
	// (random_effects_counted is then true), and are left out when they are redrawn. Fitted models have no aliased
	// columns (the fit refuses them). obs_per_coefficient = n / coefficients.
	double coefficients = 0;
	bool random_effects_counted = false;
	double obs_per_coefficient = 0;

	// False when there are too many estimated coefficients for the number of observations for the test to be
	// reliable: the observed residuals come from a fit that absorbed p coefficients, the simulated ones do not (no
	// refit), and correct models are then rejected too often (audit A8-F14). Rules (residual_test_reliable): the
	// uniformity and outlier tests need p / sqrt(n) <= 3 (2.5 when random effects are counted, 1.5 for 0/1
	// responses), the dispersion test n / p >= its threshold. The
	// statistic and p-value are computed all the same; no verdict should be drawn. guard_note is the sentence that
	// replaces the verdicts (empty when every test is reliable).
	bool ks_reliable = true;
	bool outliers_reliable = true;
	bool dispersion_reliable = true;
	std::string guard_note;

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

	// With keep_simulations: the simulated responses, observation by observation (simulations[i * nsim + s]). For
	// an AR(1) GAM, on the decorrelated scale (the transformed simulations; see the header).
	std::vector<double> simulations;
};

// Everything the simulation reads, copied from a model by prepare_scaled_residuals: the computation itself
// (compute_scaled_residuals on an input) reads no field of the model, so it can run in another thread while the model
// is refitted, removed or moved.
struct ScaledResidualInput;

// Checks that the residuals can be computed and copies what they need. Throws std::runtime_error with a message for
// the user when they cannot be computed: no data, invalid options, a random-effects design missing from a file saved
// by an earlier version, or a fit whose residual scale is zero (an essentially perfect fit, for which the scaled
// residuals are not defined).
std::shared_ptr<const ScaledResidualInput> prepare_scaled_residuals(const Model &m,
                                                                    const ScaledResidualOptions &options);

// Computes DHARMa-style simulation-based scaled residuals and their tests. Throws ScaledResidualsCancelled when
// options.cancel is set during the computation.
ScaledResidualResult compute_scaled_residuals(const ScaledResidualInput &input);

// prepare_scaled_residuals and compute_scaled_residuals in one call.
ScaledResidualResult compute_scaled_residuals(const Model &m, const ScaledResidualOptions &options);
ScaledResidualResult compute_scaled_residuals(const Model &m);

// True for the families whose dispersion test can detect over- or underdispersion: the Poisson family only (for
// 0/1 responses the variance is fixed by the mean, and for the other families the scale is estimated).
bool dispersion_test_informative(const String &family);

// Whether a test is reliable with p estimated coefficients (not redrawn) and n observations (see
// ScaledResidualResult::ks_reliable). Chosen from simulations of correct models (hand-over note of fix batch 12):
// the false rejections of the uniformity and outlier tests grow with p / sqrt(n), not with n / p (at most 2.7 % of
// correct models with p / sqrt(n) <= 3 in every design, 16 to 89 % above 5.8); those of the corrected Poisson
// dispersion test with n / p. With conditional simulation of a model with random effects, they are counted in p for
// their effective degrees of freedom, and the limit of the first two is lower (`limit`): 2.5, and 1.5 for 0/1 responses.
// In simulations of correct mixed models (2026-12-26; six families, 200 to 3,000 observations, one or two grouping
// factors, 130 to 240 data sets for the designs near the limits), the two tests rejected at most 6.5 % of the models up
// to 2.5, and the outlier test 10 % at 2.9; for logistic models the uniformity test rejected 4.4 % at 1.6, 9 % at 2.0
// and 11 to 16 % from 2.4 to 2.7. The dispersion test of correct Poisson mixed models rejected 1 to 9.5 % of them, with
// n / p from 4.6 to 16.
enum class ResidualTest { Uniformity, Outliers, Dispersion };
constexpr double max_coefficients_per_sqrt_n = 3.0;
constexpr double max_coefficients_per_sqrt_n_conditional = 2.5;          // random effects counted in p
constexpr double max_coefficients_per_sqrt_n_conditional_binary = 1.5;   // the same, 0/1 responses
double min_obs_per_coefficient_dispersion();
bool residual_test_reliable(ResidualTest test, double n, double p, double limit = max_coefficients_per_sqrt_n);

// The sentence that replaces the verdict of a test that is not reliable.
std::string too_many_coefficients_note(double p, double n, bool random_effects = false);

// The sentence that replaces the verdict of the dispersion test for the other families.
const char *dispersion_not_informative_note(const String &family);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_SCALED_RESIDUALS_HPP
