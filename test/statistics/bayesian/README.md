# Bayesian statistics validation

The suite compares the Bayesian fits with several kinds of references, in the
layout of `../frequentist/`:

```
bayesian/
├── README.md
├── _helpers.R                           ← shared brms-side helpers
├── gen_reference_<name>.R / .py         ← generators of the references
├── reference_<name>.json                ← committed references
├── test_<name>.phon                     ← phon-side checks
├── inla/                                ← models from a book on R-INLA
└── run_all.phon                         ← the whole suite
```

- **brms (Stan)**, with the priors of the fit: one test per family
  (`test_gaussian`, `test_binomial`, `test_poisson`, `test_negbin`,
  `test_beta`, `test_student`), contrasts and predictions of small samples
  (`test_glm_posthoc`), GAMs (`test_gam`, `test_gam_predictions`, `test_gam_tails`,
  `test_student_gam_nu`, `test_gam_correction`),
  several random terms (`test_loo_several`, sampled with rstan) or with many
  correlated random effects (`test_large_covariance`, sampled with rstan),
  real data (`test_real_schwa`, `test_negbin_owls`), models with many
  hyperparameters (`test_highdim`), conditional posteriors
  (`test_mixed_conditional`) and the predictive check (`test_ppc`).
- **R-INLA**, in `inla/`, an approximation of the same class, on 15 models
  from a book; three of them are compared with exact posteriors or Stan
  instead, where R-INLA is less accurate than the engine (`inla/README.md`).
- **Exact calculations** (closed forms, quadrature or grid integration)
  where they exist: `test_fixed_posterior`, `test_stress_audit` (separated data
  of an external audit, `../frequentist/gen_reference_stress_audit.py`), `test_mixed_posterior`,
  `test_integration_rule`, `test_few_levels`, `test_log_marginal`, `test_loo_sparse`,
  `test_glm_large`, `test_glm_cells`, `test_loo_mixed`, `test_raw_priors`, `test_posthoc_mixture`, and `test_inla_gitbook`
  (thirty models from another book on R-INLA, Gómez-Rubio 2020; two of them are
  compared with Stan. The data and their licences are in
  `../../data/inla_gitbook/README.md`). `test_gaussian_loo` compares LOO-IC with
  fits without each observation, and `test_loo_outliers` the LOO-IC of Gaussian
  mixed models and GAMs with independent calculations; `test_loo_dispersion` does
  the same for negative binomial, beta and Student-t models.
- **Other R packages**: `emmeans` for marginal means (`test_posthoc`) and
  `loo` for the comparison of models (`test_comparison`).

The remaining tests check properties of the engine, such as the default
priors (`test_prior_defaults`), the invariance to the units of the
variables (`test_mixed_units`, `test_student_gam_units`), the warnings of
large models (`test_bayesian_range`), the supported responses
(`test_response_support`), the fitted values, R² and
log-likelihood (`test_fitted_values`), the coding of factors by sum contrasts
(`test_sum_contrasts_bayes`), the storage of saved models
(`test_posterior_storage`) and the results of equivalent fits
(`test_invariance`, see below).

Run the suite from the repository root (about 15 minutes on one core):

    phon_stats -I test/statistics/lib test/statistics/bayesian/run_all.phon

## Reference engine

`brms` 2.20+ with HMC sampling via Stan, matched-prior on every
random-effect SD, residual SD, and fixed-effect coefficient. The
prior dictionary is fixed across families:

| Phonometrica spec                | brms equivalent                                         |
|----------------------------------|---------------------------------------------------------|
| `set_fixed(p, 0, 10)`            | `prior(normal(0, 10), class = b)` (the slopes; the default intercept prior is brms' `class = Intercept`, at the means of the predictors) |
| `set_variance(p, "pc", 1, 0.05)` | `prior(exponential(2.9957), class = sd)`                |
| `set_residual(p, "pc", 1, 0.05)` | `prior(exponential(2.9957), class = sigma)`             |
| `set_negbin_theta(p, 1, 0.01)`   | `prior(gamma(1, 0.01), class = shape)`                  |
| `set_beta_phi(p, 1, 0.01)`       | `prior(gamma(1, 0.01), class = phi)`                    |
| default SDs and LKJ(1) of a random term with numeric slopes | flat `class = sd`, brms' `lkj(1)`, and a Stan statement on `sd_g`, `L_g`: the PC priors on the SDs of T D Tᵀ (the effects at the means of the predictors) with the Jacobian (`_helpers.R`, fix batch 16b) |

The PC↔Exponential equivalence: PC(σ₀, α) on σ has density
λ exp(−λσ) with λ = −log(α)/σ₀. For PC(1, 0.05): λ ≈ 2.9957. brms
doesn't have a PC prior keyword, but the underlying distribution is
identical.

## Tolerances

The draws of Stan are the reference, but each of their summaries has a
Monte Carlo standard error, which is measured before a tolerance is set.
The comparisons with brms and Stan (`bayes_check_fit()`) use one rule for
every model, in units of the posterior SD of the reference
(`default_tolerance()` in `../lib/bayes_assert.phon`):

| Summary | Allowed to the engine | Monte Carlo error of the reference |
|---|---|---|
| Mean | 0.10 SD | 0.07 SD |
| SD | 0.10 SD (10%) | 0.05 SD |
| Bounds of the 95% interval | 0.10 SD | 0.15 SD |

The references do not store their Monte Carlo errors: the last column holds
the medians of 4 Monte Carlo standard errors, measured with Stan on the same
models. The comparison with Stan in `../export_r/` applies the same rule with
the stored errors.

These values are targets. A difference beyond the target of a check and
within its guard is a known gap, which the run lists at the end, apart from
the passes and the failures (see "Target and guard" in `../README.md`).

**LOO-IC and WAIC** (`ic_target()`): the difference allowed is 1, plus 4 Monte
Carlo standard errors, those of the engine (`mcse_loo`) and of the reference
combined, and 4 at most. The sampling error of the criterion across the
observations (`se_loo`) has no part in it: it was the limit until 2027-01-02,
145 units for one model, where an error of 14 would have passed. The maximum
of 4 is there because the engine can overstate its own Monte Carlo error by
far. The references written by `_helpers.R` store theirs (`loo_ic_mcse`) from
their next regeneration on.

**Log marginal likelihood**: 0.1, i.e. 10 % of a Bayes factor.

The general values are in one place each: `default_tolerance()`, `IC_TARGET`,
`IC_MC_MULT`, `IC_TARGET_MOST` and `LOG_MARGINAL_TARGET`, in
`../lib/bayes_assert.phon`.

## Known gaps

The list printed by the run is the reference. On 2027-01-02, the main groups
are:

- **Student t models with random effects** (`test_student`): ν, σ and the SD
  of a random slope, up to 1.1 posterior SD for a bound, and LOO-IC 5 to 7 units
  too high in two models.
- **Random slopes of binary responses** (`test_invariance`): the mean of the
  SD of the speakers is too low with two effects per speaker and few rows, by
  0.13 to 1.3 posterior SD, and by about 0.1 with three.
- **`s(g, bs=re)` on sparse binary data** (`test_invariance`): the SD of the
  speakers 7 and 12 % too low, without a warning.
- **Number of rows** (`test_size_switches`): where the weighted draws stop, at
  16,000 and 64,000 rows, WAIC moves by 1 to 6 units and LOO-IC by up to 2. The
  Monte Carlo error that the engine reports for LOO-IC is overstated by far.
- **Separated data under very wide priors** (`test_fixed_posterior`), and
  **too few weighted draws** (`test_gam_correction`), a case with a warning.
- **References that are not exact**: R-INLA fits other smooths
  (`inla/test_gam`), and the bounds of two SDs in `test_integration_rule` are
  read on a coarse grid.

A guard of a posterior summary is written as `tol["hyper[<name>]_mean_k"]`,
with the measured gap and its date. No model is widened as a whole.

## Invariance

`test_invariance` compares fits whose results cannot differ: the same data
in another order or with other names of the levels, the same model in two
syntaxes, and models with a random slope on a predictor so small that it
has no effect, which change the number of hyperparameters or of effects per
level, and hence the method of integration. These tests need no reference,
and their limits are the Monte Carlo errors of the fits.
`test_size_switches` does the same for the number of rows. It takes about four
minutes and is not in `run_all.phon`.

## Regenerating the references

Run each generator from this folder, one at a time, under a memory cap:

    systemd-run --user --scope -q -p MemoryMax=8G -p MemorySwapMax=0 \
        env PHON_BAYES_CORES=1 LC_ALL=C Rscript --vanilla gen_reference_<family>.R

`PHON_BAYES_CORES=1` runs the four chains one after the other (the sampler seed is the same either way, so the draws do
not depend on it). Each fit is cached in `stan_cache/` and freed before the next model; WAIC and LOO are computed
pointwise, which keeps the peak of R under 5 GB for every generator (the GAM one is the largest). The Student-t and
real-schwa generators read corpora with non-ASCII level names ("ɑ", "Provençal"; the first file also starts with a
byte-order mark): run them with `LC_ALL=C.UTF-8` instead of `LC_ALL=C`, otherwise the reference level of `Voyelle`
changes and the schwa fit is wrong without an error.
