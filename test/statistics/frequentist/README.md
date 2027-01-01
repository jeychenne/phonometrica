# Frequentist statistics validation

Validates Phonometrica's frequentist regression engine against two
R reference engines in the family tests: `lm` (Gaussian fixed-only,
closed-form OLS) and `glmmTMB` (everything mixed and non-Gaussian
fixed-effects). The regression tests of the audit findings name their
own references in the tables below.

## Layout

```
frequentist/
├── README.md
├── _helpers.R                       ← shared R helpers (jsonlite, glmmTMB)
├── gen_reference_<family>.R         ← per-family reference generators
├── gen_reference_all.R              ← runs the family generators
├── reference_<family>.json          ← generated artifacts (committed)
├── test_<family>.phon               ← per-family validation tests
└── run_all.phon                     ← orchestrator
```

## Naming convention

R names categorical coefficients as `paste0(var, level)` and the
intercept as `(Intercept)`. Phonometrica uses brackets and no parens:

| R                      | Phonometrica            |
|------------------------|-------------------------|
| `(Intercept)`          | `Intercept`             |
| `voweli`               | `vowel[i]`              |
| `voweli:genderM`       | `vowel[i]:gender[M]`    |
| `sd((Intercept)\|s)`   | `sd(Intercept\|s)`      |
| `sd(voweli\|s)`        | `sd(vowel[i]\|s)`       |
| `sd(residual)`         | `sd(residual)` (same)   |

`_helpers.R` translates names from R's convention to Phonometrica's
before serialisation (`translate_fixef_name`, `build_cat_levels`).
The JSON references therefore contain Phonometrica-format names
directly, which is also what `summarize(model)` prints in the GUI,
and the phon-side harness looks up by name without knowing R's
quirks.

If you regenerate references with an `_helpers.R` that doesn't do
the translation (anything pre-May 2026), the phon-side lookups will
all miss and you'll see `name not found` failures for every fixed
effect — re-running `Rscript gen_reference_all.R` with the current
helpers fixes it.

## Workflow

### Data and reference are a unit — always regenerate together

Each `gen_reference_<family>.R` script that produces synthetic data
**also fits and writes the reference JSON in the same `Rscript`
invocation**. The two outputs are paired: the JSON's coefficients,
log-likelihoods, and SDs are valid only against the specific draw
of the dataset that the same script wrote to CSV. Modifying the CSV
after the fact (or replacing it from a different run) silently
desynchronizes the pair — and the failures it produces look
*exactly* like an engine bias, because every coefficient drifts in
correlated ways across all five models in the family. The first
debugging session against a desynchronized pair produces a very
plausible "engine has a 3–12% bias on θ that scales with model
complexity" diagnosis that's entirely an artifact of comparing fits
on different data.

The rule, then: never edit a `<family>.csv` file directly, and
never check in a CSV without re-running its `gen_reference_<family>.R`
in the same step. The Owls dataset is the only exception (it's
fixed empirical data, not generated) and its generator reads
the CSV instead of writing it.

### 1. Generate the references (R)

Once, after a fresh clone or after R / `glmmTMB` / `lme4` /
`_helpers.R` updates:

```
Rscript gen_reference_all.R
```

This runs every synthetic-data generator and writes a matched
`<family>.csv` + `reference_<family>.json` pair for each, then
`gen_reference_negbin_owls.R`, which only writes its reference.

Or any single-family generator when only one family changed:

```
Rscript gen_reference_gaussian.R
Rscript gen_reference_beta.R
```

The slow ones are `gen_reference_beta.R` (large dataset, ~7000 obs,
multiple random-slope models) and `gen_reference_real_schwa.R`
(~1200-level word random intercept on real data). On a modern
machine the full set takes ~1–2 minutes.

### 2. Run the phon tests

```
phonometrica run_all.phon
```

`run_all.phon` accumulates pass/fail counters via the shared
`assert.phon` module and asserts a clean run at the end (non-zero
exit code on any failure, suitable for CI).

Or per family — same surgical iteration:

```
phonometrica test_gaussian.phon
phonometrica test_negbin_owls.phon
```

## Models

Each family/dataset is exercised with five models in the same shape:

| Tag | Structure                                   | What it tests                                                  |
|-----|---------------------------------------------|----------------------------------------------------------------|
| M1  | fixed only, with interaction (`*`)          | Closed-form / IRLS for the simplest case                       |
| M2  | + (1\|speaker)                              | Single random intercept                                        |
| M3  | + (1+slope_var\|speaker)                    | Single cluster, random slope (covariance estimation)           |
| M4  | + (1\|speaker) + (1\|word)                  | Crossed random intercepts                                      |
| M5  | + (1+slope_var\|speaker) + (1\|word)        | Crossed RE + slope (full menagerie)                            |

The slope variable per family is the within-cluster covariate that
varies cleanly. Datasets and structure as currently committed:

| Family             | Dataset                  | M1 fixed structure          | Slope variable | Cluster  |
|--------------------|--------------------------|-----------------------------|----------------|----------|
| Gaussian           | `inst_eval.csv`          | `studage * service`         | `service`      | `s`, `d` |
| Binomial           | `binomial_schwa.csv`     | `position * style`          | `style`        | speaker, word |
| Poisson            | `poisson_disfluency.csv` | `task * age`                | `task`         | speaker, word |
| Negative binomial  | `negbin_counts.csv`      | `condition * context`       | `condition`    | subject, item |
| Negative binomial (Owls) | `owls.csv`    | `food * sex`                | `food`         | nest    |
| Beta               | `beta_accuracy.csv`      | `difficulty * domain`       | `difficulty`   | subject, item |
| Real binomial      | `schwa_eychenne2019.csv` | `dialect * gender + task`   | `task`         | subject, word |
| Student-t          | `monophtongues.csv`      | `Voyelle * Condition + Sexe + Age` | `Voyelle` | `Sujet`, `Mot` |

Student-t was excluded from this suite for a period, on the grounds
that the glmmTMB references were untrustworthy (most fits reported
`converged=false` or a null logLik). It was re-enabled on 21/11/2026,
after those failures were traced to the **scale of the response**
rather than to the family: glmmTMB's `t_family` diverges on a Hz-scale
response (nu runs to 1e18 and beyond) but converges cleanly on
`monophtongues.csv`, whose response has SD ~ 1.17. Multiplying that
same response by 500 reproduces the divergence, which rules out the
dataset as the explanation.

The two engines were also confirmed to parameterise the Student-t
identically: `sigma(m)` is the *scale* (not the SD) and
`family_params(m)` gives nu, and feeding both into the engine's own
`student_loglik` reproduces `logLik(m)` to ~3e-12. All five models
agree on every reported quantity, nu included, to within 1.7e-3
relative.

Note that nu had never actually been compared before this: the
extractor read it from the dispersion submodel, which does not exist
for `t_family`, so the reference shipped with no `nu` field and
`check_optional()` skipped the comparison. Both the extractor and the
reference were fixed in the same pass, and nu is now skipped only past
`NU_COMPARISON_CUTOFF = 1000`, which is the engine's own clamp.

### Audit regression tests (not in the M1–M5 shape)

These tests check fixes of the 2026-12 audit of the engine against
references that are not a glmmTMB fit of the same model (the exact
maximum likelihood, or R's reading of a formula):

| Test | Generator | Data | What it tests |
|------|-----------|------|---------------|
| `test_student_nu_bound.phon` | `gen_reference_student_nu_bound.R` | `student_nu_bound/*.csv` (9 simulated `y ~ x` datasets) | Student t near and on the bounds of nu = [2, 1000] against direct ML with `dt()` (finding A1-F1): log-likelihood within 1e-4 of the constrained maximum, and nu on a bound flagged (`well_identified = false`, warning) |
| `test_beta_mixed_ml.phon` | `gen_reference_beta_mixed_ml.R` | `beta_mixed_ml/{a,b}.csv` (`y ~ x + (1\|s)`, phi = 15 and 2) | Beta mixed models against the exact ML by adaptive Gauss-Hermite quadrature and glmmTMB (finding A1-F2): estimates, phi, SD, and the Laplace log-likelihood |
| `test_design_coding.phon` | `gen_reference_design_coding.R` | `design_coding/{coding,grid}.csv` | Coding of factors by R's margin rule (finding A2-F1): the formulas without an intercept or lower-order terms of the audit (`y ~ 0 + a`, `y ~ a + a:x`, `y ~ x:a`...) against `lm`, `glm` and `lmer` (columns by name, coefficients, SE, RSS, df, log-likelihood); the rank-deficient ones (`y ~ a:b`) refused with an estimable alternative; `predict()` against `predict(se.fit = TRUE)`; `emmeans()` and `emtrends()` against the emmeans package (headless they return a dataset) |
| `test_formula_parser.phon` | `gen_reference_formula_parser.R` | `formula_parser/data.csv` | The formula algebra as R reads it (findings A2-F4, A3a-F10): `x * z:s`, `a:b` = `b:a`, `x:x` = `x`, `+ 1` after `- 1`, against `lm` on the same string; numbers other than 0 and 1, the response as predictor, parentheses, functions, `/`, `-` and `\|\|` refused with a named message |
| `test_rank_deficiency.phon` | `gen_reference_rank_deficiency.R` | `rank_deficiency/<family>.csv` | Rank-deficient designs (finding A2-F2), the cases of the audit's `check_rank` in six families plus mixed, GAM and random-term cases: an error naming every column R reports as NA and the cause, never a Boost message; a nearly collinear full-rank design fitted as `lm` |
| `test_data_checks.phon` | `gen_reference_data_checks.R` | `data_checks/*.csv` | Missing-value tokens and non-finite numbers in a predictor or the response (A2-F5), a column numeric but for a few cells (refused, or a factor with a reference level), `reference_levels` errors (A2-F8), offset-only models and text offsets (A2-F11) |
| `test_sum_contrasts.phon` | `gen_reference_sum_contrasts.R` | `sum_contrasts.csv` (24 speakers, 3 vowels x 2 contexts, unbalanced) | Sum contrasts (the option `contrasts` of `fit()`): coefficients, SE, log-likelihood, fitted values and marginal means against `lm`, `glm`, `lmer` (ML, REML), `glmer` and emmeans with the same contrast matrices; the same models with treatment contrasts; factors with one column per level; GAMs; comparison, predictions and errors |
| `test_joint_tests.phon` | `gen_reference_joint_tests.R` | `sum_contrasts.csv` | Joint tests of the terms (`joint_tests()`): F, degrees of freedom and p against `joint_tests()` of emmeans for `lm`, `glm`, `lmer` and `glmer`; the type III tests of `car::Anova` on sum contrasts and of `anova()` of lmerTest for models with factors only; `contestMD()` of lmerTest on the same orthonormal contrasts for the denominator degrees of freedom of mixed models; the same tests for every coding and reference level; GAMs, text and errors |
| `test_vif.phon` | `gen_reference_vif.R` | `collinearity.csv` | Variance inflation factors of the terms (`vif()`): `vif()` of car on the same model (values as coded), and on the model fitted with centered covariates and sum contrasts, for `lm`, `glm` and `lmer`; the term responsible for a high value; the same values for every coding and reference level; models that are not hierarchical, GAMs, Bayesian models, text and errors |
| `test_external_audit.phon` | `gen_reference_external_audit.R` | `external_audit/*.tsv` | Regression tests of the external audit of 2026-12 (see `../../../dev/audit-ledger.md`): comparisons refused (06, 07), slopes along a by-variable (04), joint tests and units (12), nested groups whose values contain a colon (05), scaled residuals of beta responses near a bound and in small units (02, 13), AR(1) series whose first row is incomplete (N7), marginal and conditional R² of mixed models with random slopes, counts, proportions and offsets (N8), R² of GAMs with an offset (N10b), AIC and BIC of GAMs of six families (N10a); against mgcv, lme4, glmmTMB, emmeans and the published formulas |
| `test_stress_audit.phon` | `gen_reference_stress_audit.py` | `stress_audit/*.tsv` | The offline checks of the external stress-test audit of 2026-12-31, against its Python targets: binary responses by quadrature with 1 to 101 nodes, separated data and a control, log-F0 with octave errors (least squares, Student t), beta regression of the gasoline yields with responses of 0, 1 and 1e-10 |

The Bayesian counterpart of the first is
`../bayesian/test_student_nu_bound.phon`, whose generator computes the
posterior mode of the default model directly from the same data.

## Reference engine of the negative binomial family

For most families the choice of a reference engine is arbitrary:
`glmmTMB`, `lme4` and Phonometrica maximise the same Laplace
approximation, and `glmmTMB` is used for consistency. The negative
binomial family is the exception. Its log link is not canonical, so
that the observed and the expected information differ, and the two
packages do not use the same one in the Laplace approximation:

- `glmmTMB` takes the observed information, the curvature of the
  log-likelihood at the mode of the random effects. Phonometrica does
  the same (`Family::observed_weights`, audit A3b-F3).
- `lme4::glmer.nb` takes the expected information (the PIRLS weights).

These are two objectives, not two optimisers on one objective. On M2
of the Owls data, `glmmTMB`'s objective evaluated at the estimates of
`glmer.nb` is −1744.088, where `glmer.nb` reports −1744.235, and
`glmmTMB`'s own maximum is −1744.064. The estimates differ accordingly
on these data: by 0.05 to 0.17 in log-likelihood, by 1% on the
intercept of M2 and by 5% on the food slope of M3 and M5.
`lme4::glmer.nb` is therefore not a reference for this family.

The Owls test (`test_negbin_owls.phon`) is the harder of the two
negative binomial data sets. Owls (Roulin & Bersier 2007) has a
food-treatment slope SD ≈ 1.06, almost seven times the intercept
SD ≈ 0.16, with a correlation of 0.8 to 0.9 between the two effects.
The synthetic counts of `test_negbin.phon` have a moderate slope
variance and crossed random effects.

Until December 2026 the engine took the expected information, and the
Owls test was compared with `lme4::glmer.nb` (M3 failed with an error
of the optimiser, and was listed as a known limitation). Both ended
with the audit fixes of the mixed models: the five models now agree
with `glmmTMB` 1.1.14 to 5e-8 on the log-likelihood and to 1.4e-5 on
the coefficients.

## Tolerances

Tolerances are tuned per-family in each `test_<family>.phon`. The
core `check_fit` helper takes three:

- `rtol_fit` — applied to scalar fit summaries (loglik, AIC, BIC,
  RSE, R², theta, phi, sigma, nu).
- `rtol_coef` — applied to fixed-effect estimates and SEs.
- `rtol_ranef` — applied to random-effect SDs (with a 1.0 absolute
  floor so near-zero SDs don't fail spuriously).

Each tolerance has a small absolute floor in `check_fit` itself
(typically 1e-3 to 1e-2 depending on the quantity).

Notable per-family deviations from the default tight tolerances:

- **Gaussian M1** uses near-machine-precision tolerances (1e-6 on
  fit, 1e-5 on coef) since both engines compute closed-form OLS.
- **Negative binomial** uses `rtol_fit = 0.02` as a conservative
  margin. With the current synthetic dataset and a co-generated
  reference, the actual logLik agreement is ~6 decimals — the
  wider tolerance is defensive against future drift if the data
  generator is re-seeded or the engine evolves. The test banners
  still mention a "~1.3-unit additive offset" for historical
  reasons; that diagnosis came from a desynchronized data/reference
  pair (see *Data and reference are a unit*) and does not reflect
  current engine behaviour.
- **Negative binomial Owls** uses `rtol_fit = 1e-4` and
  `rtol_coef = rtol_ranef = 5e-4` for the mixed models, about ten
  times the measured gaps (see the header of the test).

When choosing tolerances for a new test, the practical rule is:
start at about ten times the measured gap, and only widen further
if a specific dataset has weakly identified parameters. A random-effect
SD below 1 is compared in absolute value (the scale of `check` is
max(|expected|, 1)). See the comment block at the top of each
`test_<family>.phon` for the rationale behind specific values.

## Adding a new family or model

1. Write `gen_reference_<family>.R` next to its peers; source
   `_helpers.R` and call `build_model_entry()` for each model. If
   the family generates synthetic data, `set.seed(...)` and write
   the CSV and JSON in the same script run — never separate steps.
2. Add a `Rscript gen_reference_<family>.R` line (or a new
   `source(...)` entry) to `gen_reference_all.R`.
3. Write `test_<family>.phon`. The pattern is fixed: import
   `../lib/assert`, load the JSON, fit each model, call
   `A.fit_and_check("M<n>", formula, d, family, refs["M<n>"], rtol_fit, rtol_coef, rtol_ranef)`.
4. Add the family to `run_all.phon`'s `test_files` list.
5. Commit the regenerated `<family>.csv` + `reference_<family>.json`
   alongside the code.

If your reference needs a non-standard fit summary field (e.g. a
custom dispersion parameter), extend `check_fit` in
`../lib/assert.phon` — the existing scaffolding (loglik, AIC, BIC,
rse, r2, adj_r2, theta, phi, sigma, nu) covers every family in this
suite.
