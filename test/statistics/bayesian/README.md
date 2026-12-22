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
├── inla/                                ← references from R-INLA
└── run_all.phon                         ← the whole suite
```

- **brms (Stan)**, with the priors of the fit: one test per family
  (`test_gaussian`, `test_binomial`, `test_poisson`, `test_negbin`,
  `test_beta`, `test_student`), GAMs (`test_gam`, `test_student_gam_nu`, `test_gam_correction`),
  real data (`test_real_schwa`, `test_negbin_owls`), models with many
  hyperparameters (`test_highdim`), conditional posteriors
  (`test_mixed_conditional`) and the predictive check (`test_ppc`).
- **R-INLA**, in `inla/`, for the models that both programs approximate
  in the same way.
- **Exact calculations** (closed forms, quadrature or grid integration)
  where they exist: `test_fixed_posterior`, `test_mixed_posterior`,
  `test_integration_rule`, `test_log_marginal`, `test_loo_sparse`,
  `test_raw_priors`, `test_posthoc_mixture`.
- **Other R packages**: `emmeans` for marginal means (`test_posthoc`) and
  `loo` for the comparison of models (`test_comparison`).

The remaining tests check properties of the engine, such as the default
priors (`test_prior_defaults`), the invariance to the units of the
variables (`test_mixed_units`, `test_student_gam_units`), the warnings of
large models (`test_bayesian_range`), the supported responses
(`test_response_support`) and the storage of saved models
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
The tolerances are stated in posterior standard deviations for means and
as relative errors for standard deviations; some models have wider ones,
with the reason given in the test.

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
