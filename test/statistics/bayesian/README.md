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
  `test_glm_large`, `test_loo_mixed`, `test_raw_priors`, `test_posthoc_mixture`, and `test_inla_gitbook`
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
(`test_sum_contrasts_bayes`) and the storage of saved models
(`test_posterior_storage`).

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

A few hyperparameters lie outside this rule: ν, σ and the SDs of some random
effects in three Student t models (`test_student`), and the SD of one random
effect in two models of `test_real_schwa` and in one model of
`test_negbin_owls` and of `test_highdim`. Each has a limit of its own for the summary concerned
(`tol["hyper[<name>]_mean_k"]`), with the measured gap and its date, so that
the gap cannot grow unnoticed. No model is widened as a whole.

`test_gam` also checks every coefficient and hyperparameter with its own
rule (`gam_tolerance()`). The tests of `inla/` follow the rule above, with
the error of their own references in place of the Monte Carlo error
(`inla_tolerance()`, `exact_tolerance()`). The other
tests state their tolerances where they apply them.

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
