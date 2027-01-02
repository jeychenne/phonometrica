# Bayesian INLA-reference validation

Fifteen models adapted from a book on R-INLA, a second set of references
besides the brms-based suite in the parent directory. R-INLA belongs to the
same class of methods as Phonometrica's engine (a Laplace approximation,
then integration over the hyperparameters), but it is an approximation too:
it serves as an independent implementation, not as the truth. Where a better
reference exists, the tests use it.

| Models | Reference | File |
|---|---|---|
| B1, B2, B4 (linear models), G1–G6 (GLMs), R4 (Poisson, random intercept) | R-INLA | `reference_blr.json`, `reference_glm.json`, `reference_glmm.json` |
| R1, R2 (Gaussian, random intercept) | Exact posterior, on a grid of the two SDs | `reference_glmm_exact.json` |
| R5 (binomial, random intercept) | Stan (values in `test_glmm.phon`) | |
| M_A, M_K (GAMs) | R-INLA, for the few quantities that the two smooth bases share | `reference_gam.json` |

Models adapted from *Bayesian Regression Modeling with INLA* by
Wang, Yue & Faraway (2018), via the GPL-3 `brinla` companion package:
<https://github.com/julianfaraway/brinla>.

## Suite coverage

* **`test_blr.phon`** (Ch3, Bayesian linear regression): usair full, usair
  reduced, painrelief ANOVA.
* **`test_glm.phon`** (Ch4, GLMs): lowbwt binomial full and reduced, AIDS
  Poisson linear and log, crab negative binomial and Poisson.
* **`test_glmm.phon`** (Ch5, mixed models): reeds and reading (Gaussian),
  nitrofen (Poisson), ohio (binomial), all with a random intercept.
* **`test_gam.phon`** (Ch9, GAMs): simulated Gaussian model with four
  smooths, kyphosis binomial model with three. The bases differ (cubic
  regression splines in Phonometrica, `rw2` random walks in R-INLA), so that
  only WAIC, p_WAIC and the residual SD are compared, and the test guards
  against degenerate fits. The validation of Bayesian GAMs on the same basis,
  penalties and priors is `../test_gam.phon` (Stan).

Two models of the book are left out:

* the reading model with a correlated random slope: `iid2d` has a
  Wishart-like prior on the covariance matrix, which does not match
  Phonometrica's priors on each SD. Random slopes are compared with brms and
  Stan in the parent directory;
* the Student t model on usair (see "Student t" below).

Models that rely on INLA-only structures (copies for ridge regression,
AR(1) and `iid2d` outside of `(x|g)` translations, `besag` spatial
priors, SPDE meshes, zero-inflated families, Gamma family) are omitted
because they don't translate to Phonometrica's formula API.

## Running the suite

First (re)generate the data CSVs and references on R:

```
Rscript gen_data_brinla.R        # one-time, datasets to test/data/
Rscript gen_reference_blr.R
Rscript gen_reference_glm.R
Rscript gen_reference_glmm.R
Rscript gen_reference_glmm_exact.R   # base R and jsonlite only, no INLA
Rscript gen_reference_gam.R
```

`gen_data_brinla.R` requires the R packages `brinla`, `boot`, `dplyr`,
`tidyr`, `mgcv`. The reference generators additionally need `INLA`
and `jsonlite` (the current references come from INLA 25.10.19).

Then run the phon side:

```
# one chapter, from this directory
phon_stats -I ../../lib test_blr.phon

# the whole Bayesian suite (brms- and INLA-referenced), from ../
phon_stats -I ../lib run_all.phon
```

There is no `run_all.phon` in this directory: `initialize.phon` makes it
importable as the module `inla`, and `../run_all.phon` imports that.

## Prior matching

Reference models are fit with priors that mirror Phonometrica's
default priors (`resolve_default_priors` in `fitting.cpp`; fix batch 16):

| Phonometrica default                       | INLA equivalent                                                                                                |
|--------------------------------------------|----------------------------------------------------------------------------------------------------------------|
| fixed effects: independent normals on C β  | INLA is given `Z = X C⁻¹` (columns `phon_z1`...), whose coefficients are C β, with `control.fixed`: `mean.intercept = m`, `prec.intercept = 1/s^2`, `prec` = `(d_k/s)^2` per column; the coefficients of X are read back as linear combinations (`phon_inla_fixed` in `_helpers.R`) |
| `set_variance(p, "pc", U, α)`              | `f(g, model="iid", hyper = list(prec = list(prior="pc.prec", param = c(U, α))))`                               |
| `set_residual(p, "pc", U, α)` (gaussian only) | `control.family$hyper$prec = list(prior = "pc.prec", param = c(U, α))` |
| `set_negbin_theta(p, 1, 0.01)` | `control.family$hyper$theta = list(prior = "loggamma", param = c(1, 0.01))`: a Gamma(1, 0.01) prior on `size` = θ, the Jacobian of the log included |

C (`phon_prior_matrix`): the intercept row holds the means of the columns
(the intercept prior is on the linear predictor at the means of the
predictors), and each other row centres the numeric variables inside the
product columns (det C = 1). `s = 2.5 · sd(y)` for gaussian/student,
`max(2.5, 2.5 · sd(y_link))` otherwise, with `y_link` the response on the
link scale (`logit(y)` clamped for binomial/beta, `log(y + 0.5)` for
poisson/negbin); `m` = link(mean(y)); `d_k` the SD of the numeric
variables of column k (1 for a factor) — identical to the brms suite's
helpers, so both reference engines stay prior-matched to Phonometrica.

INLA's `pc.prec(U, α)` is defined as P(σ > U) = α on the SD scale,
exactly matching Phonometrica's `PC(u, α)` parameterisation.

### Student t

On INLA 25.10.19, no `family = "T"` configuration gives a usable fit of the
usair data (`probe_b3.R` reproduces both failures):

* `inla.mode = "compact"` (the default) and `"experimental"` stop on a
  Q-matrix that is not positive definite (`tabulate-Qfunc.c:121`), whatever
  the priors, those of brinla included;
* `inla.mode = "classic"` completes, but returns a degenerate fit without a
  warning: intercept ≈ 0.05 for data with a mean of about 30, slopes of order
  10⁻³, σ ≈ 37 (larger than `sd(y)` ≈ 23).

`gen_reference_blr.R` keeps the code of this fit as a commented block.
Student t models are compared with brms and Stan in `../test_student.phon`.

## Tolerances

The limits are in units of the posterior SD of the reference, by the rule of
the whole Bayesian suite (`../../lib/bayes_assert.phon`): 0.10 SD allowed to
the engine for the mean, the SD and each bound of the 95% interval, plus the
error of the reference:

| Function | Reference | Error of the reference |
|---|---|---|
| `exact_tolerance()` | exact (R1, R2) | none |
| `inla_tolerance()` | R-INLA | bounds: 0.15 SD |
| `default_tolerance()` | Stan (R5) | Monte Carlo error: 0.07 (mean), 0.05 (SD), 0.15 (bounds) |

WAIC follows the rule of LOO-IC and WAIC of the same suite.

The known gaps listed by the run for these tests are errors or differences of
R-INLA, not of the engine: WAIC, p_WAIC and the residual SD of the two GAMs, whose
smooths are not the same in the two programs, and WAIC of G1, 222.03 in R-INLA
for an exact value of 223.43 (importance sampling) and 223.55 in the engine.

## Accuracy of R-INLA on these models

Largest difference in any summary, in posterior SDs, measured on 26/12/2026
with the default settings of R-INLA:

| Model | Better reference | Parameters | R-INLA | Phonometrica |
|---|---|---|---|---|
| R1, reeds | exact | SDs | 0.58 | 0.03 |
| R2, reading | exact | SDs | 0.16 | 0.05 |
| G1, lowbwt | exact (importance sampling) | coefficients | 0.20 | 0.04 |

In G1, the intervals of R-INLA are symmetric, whereas the posterior is skewed.
In R5, the Laplace approximation is poor (four binary observations per child):
R-INLA has the child SD at 1.960 and Stan at 2.207 (posterior SD 0.189); the
engine, which corrects its own approximation, has 2.198.

A gap between Phonometrica and Stan can therefore be examined with R-INLA: if
R-INLA shows the same gap, it probably comes from the Laplace approximation;
if not, from Phonometrica's implementation. An agreement with R-INLA alone does not
validate a model.

## License

brinla is GPL-3. Phonometrica is GPL-3. Models are adapted (not
verbatim) — formula syntax follows Phonometrica's `(x|g)` convention
rather than INLA's `iid2d`+`copy`, and transformations like
`I(conc/300)` or `log(TIME)` are precomputed columns rather than
formula expressions, since Phonometrica's formula parser is
intentionally strict.
