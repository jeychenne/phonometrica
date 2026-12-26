# Audit ledger: statistical code

Audit: `Phonometrica-statistics-audit.md` (independent AI model, audited commit `78ba0e51`).
Branch: `statistics-audit-fixes`, from `main` (`725d49c1`), not from `modern-ui`: `modern-ui` (`22df69d7`) is an ancestor of
`main`, 214 commits behind, and does not contain the audited commit.

## Setup

- Headless build: `cmake -DCMAKE_BUILD_TYPE=Release -DPHON_BUILD_TESTS=ON`, no GUI, in `~/Temp/phonometrica/build/audit-stats`.
- Suites: `phon_stats -I test/statistics/lib run_all.phon` in `test/statistics/frequentist` and `test/statistics/bayesian`;
  C++ tests with `ctest`.
- R 4.5.2 with mgcv 1.9.4, lme4 1.1.38, lmerTest 3.2.0, emmeans 2.0.1, glmmTMB 1.1.14, DHARMa 0.4.7, brms 2.23.0, rstan 2.32.7,
  loo 2.9.0. Not available: INLA, betareg, itsadug, gratia.

## Baseline (before any change)

| Suite | Result |
|---|---|
| Frequentist | 49270 passed, 0 failed |
| Bayesian | 8528 passed, 0 failed |
| ctest | 13 of 13 passed |

The audit's probes were run again on this build: same results as its logs (differences in the last digits printed only).

## Results at the end

| Suite | Result |
|---|---|
| Frequentist | 49430 passed, 0 failed |
| Bayesian | 8912 passed, 0 failed |
| ctest, headless build | 13 of 13 passed |
| ctest, application build (GUI, scripts) | 92 of 92 passed, statistics suites excluded |
| Exported R scripts (`run_export_r.sh`) | every model agrees with R; 88 Bayesian models agree with the stored results of Stan |

Each fix has its commit, and the test of each fix was run before and after it (10: the text only, not the caption of the plot; 09 and
05b: `tools/test_effects_tab.cpp`). The full suites were run on batches of commits, not after each one: 01 and 06; then 02 to 05, 07 to 10,
12, 13 and N1; then N2 and N3; then the final state. No tolerance was widened, and the corrections changed no expected value. The check P5 of
`test_gam_fs_tp.phon`, which passed because of N1, now states that the degrees of freedom are undefined.

### Decisions of the author (10, 11, N1, N10a, N10b)

These five changes were approved by the author and made after the corrections. They change a convention or an estimand, so that some
expected values changed with them; each new value comes from outside the code under test:

- `test_model_comparison.phon` and `tools/test_model_comparison.cpp`: number of parameters of a GAM, 6.79 before, 7.11 now (7.110398 in mgcv).
- `test_posthoc.phon` and `test_posthoc_mixture.phon`: Bayesian means on the response scale, the inverse link before, now computed by the
  test from the quantiles of the posterior. Tolerance: 0.01 SD, and 0.04 SD where the model keeps draws (8,000 at most, measured 0.024).
- `test_external_audit.phon` (Bayesian), section 10: the text of the table.

The export check found a disagreement of 2.3 in a BIC. The cause was the default tolerance of `gam()`, which stops before an infinite
smoothing parameter: 28.31 parameters, 27.97264 with a strict tolerance, 27.97263 in Phonometrica. The exported script now sets it.

## Findings of the audit

Severity is my own, by the effect on results that a user would report. "Own check" is a check on my own data, not the audit's.

| ID | Location | Claim | Verdict | Severity | Evidence | Action | Commit |
|---|---|---|---|---|---|---|---|
| 01 | `model_comparison.cpp`, `bayesian_compare` | WAIC, LOO and Bayes factors compare probability masses with densities | CONFIRMED | High (silent) | Own check: Gaussian WAIC of a count moves by 828.96 when the response is multiplied by 1000 (2 n log 1000 = 828.93 plus the prior), the Poisson one has no unit; no warning. The frequentist comparison and the manual already refuse the pair | Fixed: no difference, no ranking, a warning | `276169a6` |
| 02 | `simulate_response.hpp`, beta | The clamp of simulated values at 1e-10 makes real values below it artificial outliers | CONFIRMED | Low (values below 1e-10 are rare) | P(Y < 1e-10) = 1e-10^a / (a B(a, b)) is 0.32 for Beta(0.05, 1): the clamp moves this mass to a point. Audit's replicates: 20/20 false rejections | Fixed: only draws that a double rounds to 0 or 1 are moved | `c25d0d2b` |
| 03 | `mixed_model.cpp`, `EtaLoglik::score` | The score clips y, the likelihood does not | CONFIRMED | Low to medium | Own check: exact quadrature in R (120 and 160 nodes agree), 8 of 60 values in the two tails: WAIC -883.188, LOO -883.174; engine -883.676, -883.662 | Fixed: WAIC -883.18830 (exact -883.18842), LOO-IC -883.17380 (exact -883.17370) | `e419b158` |
| 04 | `emmeans.cpp`, `smooth_row` | The derivative of `s(x, by = x)` omits B(x) | CONFIRMED | High when it occurs, rare | Own check: central differences of mgcv -0.8193 (SE 0.1623), engine -0.9044 (0.1879); d/dx [x f(x)] = f + x f' | Fixed: -0.134 became 0.148, the value of mgcv, in the test with another covariate | `2cadf483` |
| 05 | `predict.cpp`; effects grid of `analysis_view.cpp` | (a) Levels with ':' collide; (b) the grid of the plot lacks the columns of a nested group or of a random slope | CONFIRMED | (a) Low (needs ':' in level names), silent; (b) Medium, visible error | (a) Own check: `a:b` + `c` and `a` + `b:c` predicted 4.2268 both, lme4 4.2268 and 6.4192. (b) By reading, and by predicting from the same grid | Fixed: values with a colon are quoted in the names of levels; one column per component in the grids. Old models with two levels of the same name must be refitted | `b695984b` |
| 06 | `model_comparison.cpp`, ML scores | rho is checked, not the order of the AR(1) series | CONFIRMED | High when it occurs, rare | The covariances R1 and R2 of two orders are different, so neither model contains the other. Own check: the same rows in another order give p = 6e-12 instead of 0.155; simulation: 100 % false rejections instead of 5 % | Fixed: test refused if the series differ | `e681904f` |
| 07 | `model_comparison.cpp`, LRT | A p-value is kept (a) when the random parts are not nested, (b) after separation | PARTLY CORRECT | (a) High size of the error, but a warning is given; (b) Low | (a) Own simulation, `(1\|h)` against `x + (1\|g)`: 200/200 false rejections. (b) The LRT stays defined under separation (the likelihood has a finite supremum): engine and R `anova()` agree, 21.9487, p = 2.80e-6. The test is right, the missing part is the warning of the fit | (a) fixed: test refused. (b) not changed: the test is valid. A notice of separation in the comparison is a possible extension | `dd7d67ee` |
| 08 | `mixed_model.cpp`, cavity | A row of zeros in the design gives NaN for WAIC and LOO | CONFIRMED | Medium, visible (NaN), but the text says "good" | Own check: `y ~ 0 + x` with x = 0 in some rows, NaN for Poisson with a random slope and negative binomial. The predictive density at v = 0 is the likelihood at the mean | Fixed: finite values, within 0.08 of numerical integration on 60 rows; a missing criterion is no longer called reliable | `e36cc385` |
| 09 | `analysis_view.cpp`, `compute_source_stats` | The grids of the plots use rows that are not in the fit | CONFIRMED | Medium: silent, and frequent with missing values; displays only | By reading: every row of the table is used, `source_rows` is ignored. The marginal means use the rows of the fit | Fixed | `5884718c` |
| 10 | `posthoc_text.cpp`, captions | "Posterior mean" of a back-transformed value | PARTLY CORRECT | Low | The value is the inverse link of the posterior mean, and the SD the delta method: a legitimate summary under a wrong name. For a count, 4.4 % below the posterior mean when the SD of the linear predictor is 0.3 | Labels fixed. Decision of the author: the posterior mean and SD on the response scale, in the marginal means, the predictions and the effect plots; within 0.02 SD of Stan on 24 values, where the old ones were up to 0.37 SD away | `5af98cf3`, `a062df82` |
| 11 | `analysis_view.cpp`, `plotResidualACF` | The ACF joins independent series | CONVENTION | Low | R's `acf()` does the same and the manual defines a lag as rows apart. The joins attenuate lag 1 by about 1/L: 0.54 instead of 0.60 with series of 10, 0.59 with series of 50 | Decision of the author: within the series when they are known (AR(1) models, concordances in long layout); unchanged otherwise | `03bbe5d4` |
| 12 | `emmeans.cpp`, `joint_tests` | A change of unit empties the table | CONFIRMED | Medium: silent loss of rows | Own check: `y ~ g + x` with x in other units (sd 1e11): no row at all; R gives F = 2.108 for g in both units | Fixed | `a79cfd9d` |
| 13 | `scaled_residuals.cpp` | The floor of 1e-10 on the residual SD depends on the unit | CONFIRMED | Low (needs a residual SD below 1e-10) | Own check: y x 1e-12, KS p = 0.001 instead of 0.564 | Fixed | `fe994325` |

## New findings

| ID | Location | Problem | Verdict | Severity | Evidence | Action | Commit |
|---|---|---|---|---|---|---|---|
| N1 | `test/statistics/lib/stat_assert.phon`; interpreter, `compare_ordered` | In the scripting language, `nan <= 1` is true: an assertion of the form "difference <= tolerance" accepted nan | CONFIRMED | Test infrastructure; scripts of users are concerned as well | A build with IEEE comparisons gave no hidden failure: only one check of undefined degrees of freedom (P5), now explicit | Assertions fixed. Decision of the author: comparisons with nan are false, and nan comes last in sorted lists | `70a37914`, `1435278e` |
| N2 | `prior.hpp`, `covariance_factors`; `mixed_model.cpp`, `emmeans.cpp`, `waic.hpp`, `fitting.cpp` | SDs bounded below by 1e-10 in the unit of the data, in Bayesian models | CONFIRMED | Medium, silent, but only with extreme units | Poisson random slope with x multiplied by 1e8: slope SD 0.038 instead of 0.114, WAIC off by 1.7. Response multiplied by 1e-12: pd 0.508 instead of 1. Nothing at 1e6 and 1e-6 | Fixed: invariant to 1e-8 | `5eedf5ac` |
| N3 | `mixed_model.cpp`, `mixed_model_mode` | "Constant within every level" judged with an absolute limit | CONFIRMED | Low: a false warning | Predictor with a range below 1e-10 | Fixed | `8b80c98d` |
| N4 | `column_metrics.cpp` | Z-scores and Mahalanobis distances computed from rounding errors | CONFIRMED | Medium: silent; small groups are frequent | Ten tokens at 512.3 Hz: every z-score is -0.95. Three tokens and three formants: a distance of 1.1547 for each token in 1011 of 2000 random groups, missing in the others | Fixed: missing. Distances against `mahalanobis()` | `40801d5e` |
| N5 | `data_table.cpp`, `dataset_view.cpp`, `concordance_view.cpp` | Groups by several columns joined with "\|": "a\|b", "c" and "a", "b\|c" are the same group (same error as 05) | CONFIRMED | Low: needs "\|" in the values | Test with two such groups | Fixed | `0417048a` |
| N6 | `statistics.cpp`, `data_table.cpp` | `t_test`, `correlation` and `chi_square` on constant data | CONFIRMED | Low | Seven values of 512.3: t = 2.7e14, p = 2e-85; R stops ("essentially constant") | Fixed: an error, with R's rule | `9791edb9` |
| N7 | `fitting.cpp`, AR(1) series | The mark of a series (`ar_start`) is lost with its first row, if a value is missing in it: two series are joined | CONFIRMED | Medium: silent; missing first measurements are frequent | Half of the first rows incomplete: log-likelihood -851.71 instead of -828.78, SE 0.169 instead of 0.153. mgcv has the same defect: the reference is mgcv with the marks restored. The option `series` was right | Fixed: same fit as with `series` | `2b82e38d` |
| N8 | `model.hpp`, `compute_pseudo_r2`; `analysis_view.cpp` | The marginal and conditional R² of mixed models count the variance of an offset as explained by the fixed effects | CONFIRMED | High for models with an offset, silent | `y ~ x + offset(z) + (1\|g)`: 0.966; `y - z ~ x + (1\|g)`, the same model: 0.088. Poisson model with exposure: 0.747; insight: 0.030. The definition of the manual and of Nakagawa & Schielzeth is the variance of X beta. These R² had no test | Fixed; reference values for five models | `34298eb0`, `f35579f0` |
| N9 | `explore_plot.cpp`, `plot_widget.cpp` | Absolute limits: r = 0, no regression line and a wrong ellipse for values in a small unit | CONFIRMED | Low | Energies with an SD of 1e-9: r = 0.0000 instead of 0.6744; ellipse 3.9 times too tall at an SD of 1e-8 | Fixed | `32a4580c` |
| N10 | `regression.cpp`, AIC and R² of GAMs | (a) AIC of GAMs fitted by REML or ML uses the plain EDF, mgcv the EDF corrected for the uncertainty of the smoothing parameters. (b) R² of a GAM with an offset includes the variance of the offset, as `r.sq` in mgcv, unlike the R² of linear and mixed models | CONVENTION | Low to medium | (a) Same log-likelihood as mgcv; df 4.86 and 5.32, AIC 1667.29 and 1668.20. (b) 0.967 with the offset, 0.101 without | Decision of the author: (a) EDF corrected as in mgcv: AIC within 0.001 on 59 of 60 models, 0.004 on the last; GCV and Bayesian fits unchanged. (b) offset left out | `885c0699` (a), `aa127384` (b) |

## Checks that found nothing

- 1440 frequentist mixed models on small unbalanced data (75 rows, 9 groups of 1 to 20 rows, 6 families, 3 random structures) against
  lme4 and glmmTMB: no likelihood lower than R's by more than 0.001, except in Student models on the documented bounds of nu
  (35, all reported); equal in 1222; higher in 58; R fails in 125.
- 900 GAMs (5 families, 3 formulas) against mgcv: 876 with the same score to 0.001, the same EDF to 0.1 and the same p-value to 0.02; 21 with
  a better score; 3 worse, on separated data, reported.
- 288 Bayesian mixed models on the same data: every posterior plausible given the ML estimate, except binomial random slopes, whose SDs are 2 to
  3 times the SE. Three were sampled in Stan with the same priors: the means of the coefficients agree to 0.03 SD, and the SDs of
  Phonometrica are 10 % lower at most. This is the Laplace approximation given the variances, not a defect.
- 24 difficult designs (near-collinearity, empty cells, singletons, missing values, a response shifted by 1e6, offsets over 7 orders of magnitude,
  permuted rows) against R; Bayesian models under permutation, shift and change of sign.
- By reading: posterior predictive checks, error bars, trajectories, LOESS, phonetic scales, vowel normalization, kappa, p-value adjustments.

## Known limits, not changed

- SDs of coefficients up to 10 % too low in Bayesian binomial models with random slopes on tiny data (see above).
- SEs of some singular fits (15 of the 1440, all with a warning): 1 to 17 % smaller than those of glmmTMB. Neither is a reference, since the
  usual theory does not apply on the boundary.
- The R², AIC and BIC stored in an analysis are read as they are. Must be fitted again: models with an offset and random effects (N8), GAMs
  with an offset (N10b), GAMs fitted by REML or ML (N10a; the comparison warns if old and new GAMs are mixed).
- AIC of GAMs with AR(1) residuals: slightly higher than that of `bam()`, which leaves a part of the correction out. An estimated rho counts
  as one parameter, without a correction for its uncertainty.
- Bayesian predictions for a given group (`re_form`): the posterior is approximated by a normal distribution, for the mean as for the interval.
- By reading only, not tested: the captions of the effect plots and the tooltips of the marginal means (10).
