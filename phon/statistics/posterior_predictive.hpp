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
 * Created: 07/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: posterior predictive check (PPC) of a Bayesian model (Gelman, Meng & Stern 1996).                          *
 *                                                                                                                     *
 * Every replicate is a data set drawn from the posterior predictive distribution of the model, for the rows of the    *
 * fit and new levels of its grouping factors (what posterior_predict() of brms returns with re_formula = NULL and     *
 * new levels, allow_new_levels = TRUE, sample_new_levels = "gaussian"):                                               *
 *                                                                                                                     *
 *   - A component of the posterior of the model (Model::posterior, the mixture that the coefficient table and the     *
 *     post hoc functions describe) is drawn with its weight: one value of the hyperparameters.                        *
 *   - All the coefficients are drawn together from the normal distribution of that component, with its mean (the      *
 *     skewness correction included) and its full covariance: the fixed effects and the basis coefficients of the      *
 *     smooths. A Bayesian GAM corrects the mean and the covariance of its mixture (PosteriorForm::rescaled); the      *
 *     draws are then carried to the corrected ones. The skewness that the coefficient table takes from the weighted   *
 *     draws of the fit (PosteriorForm::draws) is left out: these draws do not hold the dispersion and the smoothing   *
 *     parameters that a replicate needs.                                                                              *
 *   - The dispersion parameters (sigma, theta, phi, nu) and the covariance matrices of the random effects are those   *
 *     of the same component.                                                                                          *
 *   - The random effects are drawn afresh from them, as for the scaled residuals, whether they are written (1 + x |   *
 *     g), s(g, bs=re) or s(x, g, bs=fs) (simulate_response.hpp). The replicates are therefore data sets with new      *
 *     speakers.                                                                                                       *
 *   - The response is drawn from its distribution, with the samplers of sampling.hpp: a seed gives the same           *
 *     replicates on every platform, but for the last bits (see there).                                                *
 *                                                                                                                     *
 * Until fix batch 23 the smooths were left out, the coefficients of most models were drawn independently, and the     *
 * covariance of the random effects was its point estimate (audit A6-F4). A model that does not hold what the draws    *
 * need (a file saved by an earlier version) is refused with a message: no approximation is made in its place.         *
 *                                                                                                                     *
 * The replicates are summarised in the form that suits the family:                                                    *
 *                                                                                                                     *
 *   - Gaussian, Student t, beta: density overlay, the density of the observed response and those of 30 replicates,    *
 *     on a common grid and with a common bandwidth (Silverman's rule, the default of R's density(), from the          *
 *     observed response). The grid covers every observed value and the central 99 % of the replicated values, not     *
 *     their extremes: those of a Student t with few degrees of freedom would squeeze the curves into a corner of the  *
 *     plot.                                                                                                           *
 *   - Binomial (0/1): the observed proportions of 0 and 1, with the 5 %, 50 % and 95 % quantiles of those of the      *
 *     replicates.                                                                                                     *
 *   - Poisson, negative binomial: rootogram, the square root of the number of observations with each value, with the  *
 *     square root of the same quantiles. When some counts are above 50, the values are grouped so that there are at   *
 *     most 50 bars, and a last bar gathers the largest ones (beyond the 99 % quantile of the observed and of the      *
 *     replicated values).                                                                                             *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   - Gelman, A., Meng, X.-L. & Stern, H. (1996). Posterior predictive assessment of model fitness via realized       *
 *     discrepancies. Statistica Sinica 6(4), 733-760.                                                                 *
 *   - Kleiber, C. & Zeileis, A. (2016). Visualizing count data regressions using rootograms. The American             *
 *     Statistician 70(3), 296-303.                                                                                    *
 *   - Silverman, B. W. (1986). Density Estimation for Statistics and Data Analysis. Chapman and Hall, section 3.4.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_POSTERIOR_PREDICTIVE_HPP
#define PHONOMETRICA_POSTERIOR_PREDICTIVE_HPP

#include <vector>
#include <phon/string.hpp>
#include <phon/statistics/model.hpp>

namespace phonometrica::stats {

// One curve of (x, density) pairs evaluated on a common grid.
struct PpcDensityCurve
{
	std::vector<double> x;
	std::vector<double> y;
};


// One x-position for the discrete plot variants.  The interpretation of the
// numerical fields depends on `PosteriorPredictiveResult::kind`:
//
//   BinomialBars: x ∈ {0, 1}; obs / exp_* are proportions in [0, 1].
//   Rootogram   : x is a count, the first of the bin_width values of the bar
//                 (for the last bar of an open_ended plot, the first of all
//                 the values from x on); obs / exp_* are √(count).
struct PpcDiscretePoint
{
	double x = 0;          // category position on the x axis
	double obs = 0;        // observed value
	double exp_mean = 0;   // posterior predictive median (50 % quantile across replicates)
	double exp_lo = 0;     // posterior predictive 5 % quantile
	double exp_hi = 0;     // posterior predictive 95 % quantile
};


enum class PpcKind
{
	Density,        // Gaussian / Student t / Beta
	BinomialBars,   // Bernoulli (n_trials = 1)
	Rootogram       // Poisson / negative binomial
};


struct PosteriorPredictiveOptions
{
	int replicates = 200;           // replicated data sets (1 to 10000)
	unsigned int seed = 42;         // seed of the simulation
	bool keep_replicates = false;   // return the replicated responses (tests; memory n x replicates)
};


struct PosteriorPredictiveResult
{
	PpcKind kind = PpcKind::Density;
	String family;

	int n_replicates = 0;   // number of replicated data sets
	int n_overlay = 0;      // number of replicate curves stored in rep_densities

	// ── Density mode ───────────────────────────────────────────────
	PpcDensityCurve obs_density;
	std::vector<PpcDensityCurve> rep_densities;

	// ── BinomialBars / Rootogram modes ─────────────────────────────
	std::vector<PpcDiscretePoint> discrete;
	int bin_width = 1;         // rootogram: number of values per bar
	bool open_ended = false;   // rootogram: the last bar holds its value and every larger one

	// With keep_replicates: the replicated responses, one data set after the
	// other (replicates[r * nobs + i]).
	std::vector<double> replicates;

	// Plot labels (computed once in the engine, used by the GUI).
	String x_label;
	String y_label;
	String title;
};


// Compute a posterior predictive summary suitable for direct display.
// Throws std::runtime_error when the model lacks the structure needed for
// posterior simulation (frequentist fit, no design matrix, posterior or
// random-effect design missing from a saved analysis, etc.).  The error
// message is user-facing and is expected to be relayed to the GUI's
// diagnostic panel.
PosteriorPredictiveResult compute_posterior_predictive(const Model &m,
                                                       const PosteriorPredictiveOptions &options = PosteriorPredictiveOptions());

} // namespace phonometrica::stats

#endif // PHONOMETRICA_POSTERIOR_PREDICTIVE_HPP
