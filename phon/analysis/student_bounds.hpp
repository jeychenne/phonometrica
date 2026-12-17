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
 * Created: 12/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Numerical clamp bounds for Student-t degrees of freedom ν.                                                 *
 *                                                                                                                     *
 * Owned here rather than in family.hpp to keep prior.hpp (which consumes these bounds for the UniformPrior            *
 * student_nu default) free of the boost::math::special_functions and Eigen transitive includes that family.hpp        *
 * brings in.  All ν-clamping sites in the engine must reference these constants — refactoring NU_MAX (e.g., to        *
 * widen for very near-Gaussian datasets) is therefore a single-line change.                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_STUDENT_BOUNDS_HPP
#define PHONOMETRICA_STUDENT_BOUNDS_HPP

#include <cmath>

namespace phonometrica::stats {

// =====================================================================
// Numerical clamp on Student-t degrees of freedom ν
// =====================================================================
//
// Lower bound (NU_MIN = 2). A modelling choice, not a mathematical
// constraint: ν is restricted to [2, 1000] so that the residual variance,
// σ² ν/(ν − 2), is finite. The likelihood itself is defined for every
// ν > 0, and so are the quantities the engine computes from it: the IRLS
// weight (ν + 1)/(νσ² + r²), the observed information and the expected
// information (ν + 1)/((ν + 3)σ²) (glmmTMB's t_family only requires ν > 0,
// brms's student ν > 1). When the data have heavier tails than t₂ the
// estimate is the constrained maximum, on ν = 2, with the scale σ inflated
// to compensate; the fit then says so (a warning distinct from that of the
// upper bound, and well_identified = false), in every engine (audit
// A1-F6). Allowing ν < 2 would only need NU_MIN to change here.
//
// Upper bound (NU_MAX = 1000). Numerical convenience: as ν → ∞ the
// Student-t converges to Gaussian, so any sufficiently large value is
// "effectively Gaussian" and the distinction stops mattering.  Choice
// rationale:
//   - log(1000) ≈ 6.91 is well within double precision; CCD grid points
//     in log(ν) and the U(NU_MIN, NU_MAX) prior integrate cleanly.
//   - Amply wide for real datasets.  Datasets calling for ν > 1000 are
//     numerically indistinguishable from Gaussian, where switching to a
//     Gaussian fit is more honest than chasing larger ν.
//   - 5× wider than the historical bound of 200, which proved restrictive
//     on near-Gaussian datasets — e.g., the M5 schwa Bayesian test pinned
//     the posterior on ν at exactly 200 (sd ≈ 0) despite the data wanting
//     ν > 400.  The 200 cap was conservative; 1000 closes that mode of
//     failure without numerical cost.
//
// LOG_NU_{MIN,MAX} are runtime-initialised once via std::log (which is not
// yet constexpr in C++20).  Used by CCD grid construction and log-space
// prior integration.
//
// How the bounds are enforced. ν is optimised as log ν. The objectives
// evaluate the family at clamp(exp(log ν), NU_MIN, NU_MAX), so that any
// log ν outside [LOG_NU_MIN, LOG_NU_MAX] — a grid point, a posterior draw —
// still gives a finite value; but the objective is then exactly flat in
// that coordinate, and an optimiser that steps there sees a zero gradient
// and stops on the bound while the likelihood still rises inside it
// (audit A1-F1: ν̂ = 2 reported as converged, and in Bayesian fits a
// posterior of ν collapsed to a point). The outer optimisers of the mixed
// engine are therefore given the bounds as a box on log ν
// (mixed_model.cpp, struct Box): they never evaluate outside it, and they
// stop on a bound only when the objective decreases outwards. A final
// estimate on a bound is flagged (warning, well_identified = false).
//
// ALL ν-clamping sites in the engine MUST use these bounds:
//
//   - mixed_model.cpp: ~17 std::clamp(std::exp(theta[...]), NU_MIN, NU_MAX)
//     sites across PirlsObjective::eval, LaplaceJointObjective::eval,
//     eval_pirls_grid_point, the Bayesian post-process, and posterior
//     predictive helpers.  The three Student-t-prior sites (see invariant
//     block at student_nu_prior_log_density) are part of this set.
//
//   - mixed_model.cpp, record_grid_mixture: the ν of each component of the
//     posterior, which the posterior predictive check draws.
//
//   - prior.hpp: PriorSpec::student_nu — when a UniformPrior alternative
//     is selected, its bounds default to {NU_MIN, NU_MAX}. The default
//     GammaPrior alternative does not consult these bounds directly.
//
// Refactoring NU_MAX requires updating ONLY this file; all clamp sites
// dereference the constants directly.
inline constexpr double NU_MIN = 2.0;
inline constexpr double NU_MAX = 1000.0;

inline const double LOG_NU_MIN = std::log(NU_MIN);
inline const double LOG_NU_MAX = std::log(NU_MAX);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_STUDENT_BOUNDS_HPP
