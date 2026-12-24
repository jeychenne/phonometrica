# Export to R — self-test

`export_r()` (phon/analysis/export_r.cpp) writes a folder with the data, an R
script that refits each exported model, and Phonometrica's estimates. This test
runs the generated scripts in R and fails if R disagrees with Phonometrica.
It is the inverse of `../frequentist/`, which generates R references and
compares inward.

```
test/statistics/export_r/run_export_r.sh path/to/phon_stats             # default: no Stan run
test/statistics/export_r/run_export_r.sh --strict path/to/phon_stats    # fails on models that are not checked
test/statistics/export_r/run_export_r.sh --sample path/to/phon_stats    # samples the models that are not checked
test/statistics/export_r/run_export_r.sh --refresh path/to/phon_stats   # samples every model (also: --bayes)
test/statistics/export_r/run_export_r.sh --long path/to/phon_stats      # adds the long half, in any of these modes
```

Requires R with glmmTMB (>= 1.1.8), mgcv (>= 1.9) and jsonlite. The modes that sample also need rstan (>= 2.32) and
posterior: they compile Stan programs, and must run alone, under a memory cap. The long half (`--long`) compares the
exported programs with the brms references of the Bayesian suite that have random effects, on their full datasets
(thousands of rows, crossed factors with hundreds of levels). Exports go to `out/` (git-ignored, recreated on each run).

## Stored Stan results

A Stan run gives the posterior of one program on one dataset. Its summaries are stored in
`stan_store/<export>/<model>.json`, and the estimates of the engine are compared with them, so that a change of the
engine is checked in seconds. The key of an entry consists of the text of `model.stan` without its comments, a
fingerprint of `data.json` that ignores differences in the last digits (they depend on the compiler and on the
processor), and the sampler settings. When one of them changes, the entry of that model alone is stale: the default
mode reports it as "not checked", with the reason, and `--sample` samples it again. For changed data, the reason names
the arrays and the parts of their fingerprint that differ, with the size of the difference: when `sum_sq` and `log_rms`
are equal, the columns kept their sizes, as after a change of signs or an exchange of rows. The versions of R, rstan and
Stan are recorded in the entry, but are not in the key. The format is described in the header of `stan_store.R`.

- **Commit the entries** with the change of the export that made them necessary, and review their diff: each
  parameter has a line for its diagnostics, one for its Monte Carlo errors and one for its summaries.
- **Tolerances** are those of a direct comparison, with the Monte Carlo errors of the entry. The limits on divergent
  transitions, tree depth and R-hat apply to the stored diagnostics.
- **Mutations.** The mutated exports that the comparison must detect have their own entries (`mutation_*`).
- **Limit.** The part of `fit_bayes.R` that samples and prints the comparison only runs in the modes that sample. After
  a change of that part, sample a few exports again: `Rscript check_export_bayes.R --refresh out bayes_small bayes_rs_few`.
- **Compiled programs** are kept in `~/Temp/phonometrica/stan-cache`, or in the folder given by `PHON_STAN_CACHE`.
  `PHON_STAN_CORES=4` samples the four chains at once.

| File | Role |
|---|---|
| `test_export_r.phon` | Fits one model per case and exports it to `out/<case>/`, including formulas without an intercept or without their lower-order terms (factors are coded as in R). Exports Bayesian models of the six families to Stan, without random effects, with random terms of one column, with random slopes and their correlations, and with smooth terms, random smooths included (`bayes_*`: files written, priors stated, frequentist files unchanged by a Bayesian model in the same export), and checks that a rank-deficient formula is refused by `fit()`. |
| `export_bayes_references.phon` | The long half only: exports the models of the brms references of the Bayesian suite that have random terms (M2 to M5 of the six family references, M1 to M5 of `reference_real_schwa.json`, M3 and M5 of `reference_negbin_owls.json`, G7, G8 and P7 of `reference_highdim.json`, and `reference_mixed_units.json`) to `out/bayes_refmix_<reference>_<model>/`, with the data and default priors of the suite. |
| `check_export.R` | Runs one `fit.R` as a user would and fails unless every comparison row, for every model, is `ok` (or `flat`, an unidentified GAM smoothing parameter) and every R fit converged. |
| `check_export_bayes.R` | Runs the checks of every `fit_bayes.R` that need no sampling, compares the estimates of Phonometrica with the stored results of Stan (or samples the models first, see above), and fails unless the design check passed, at most 0.1% of the post-warmup transitions diverged (fewer are printed as a warning in the summary line), at most 1% of the transitions reached the maximum tree depth, R-hat ≤ 1.01 and Stan agrees with Phonometrica within the tolerance of the model: Monte Carlo error for Gaussian models without random effects, whose fixed-effects posterior is exact (4 MCSE + 0.01 posterior SD on the mean, SD and quantiles); for the five other families and for every model with random effects, which Phonometrica approximates, 0.10 posterior SD on the mean, the SD and the bounds, plus 4 MCSE (`RULE` in the script; the Bayesian suite applies the same rule to its brms references, see `default_tolerance()` in `lib/bayes_assert.phon`). The failures listed in `KNOWN_GAPS` (see below) do not fail the run, as long as each stays within its own limit. Models with smooth terms have the tolerances of `test_gam.phon` plus 4 MCSE, and must have passed the penalty check too. Then twelve mutations on copies of exports: a shifted column of `X`, a reversed binary response and one observation moved to another group in `idx_1` must fail the design check; a prior SD divided by 10 on ten observations, a prior of θ moved to Gamma(50, 50) on 60 negative binomial counts and the rate of the prior of the SD of a random intercept multiplied by 100 on 6 groups must fail the comparison; the matrix `T_1` of `bayes_rs_few` replaced by the identity must fail the design check, and the comparison when the check cannot rebuild it; the matrix `T_1` of `bayes_rs_raw_far` replaced by the identity, with a changed mean or with a determinant other than 1 must fail the design check; η of the LKJ prior of the same export changed from 1 to 100 must fail the comparison. Seven more mutations concern the smooths: a shifted column of a smooth and moved knots must fail the design check; a changed entry of a penalty and a changed reference SD must fail the penalty check; with the two checks reported as not run (as without mgcv), a changed reference SD, the two penalties of a tensor product swapped and a program without its log-determinant must differ from the reference. Six mutations concern the random smooths, without Stan: a shifted column, a column whose sign changes in one level only and the cubic basis in place of the thin plate one must fail the design check; a coefficient moved to another penalty, a changed entry of a penalty and a changed reference SD must fail the penalty check. The prior that the program of `bayes_gam_fs` and `bayes_gam_fs_cr` gives to the coefficients of the random smooth, evaluated from the text of its lines, must have the density given by the full penalty matrices of mgcv, whichever pair of straight lines mgcv returns on the cubic basis; the signs of the basis functions of the random smooths must follow the convention of the engine; and the `checks_fs_*` exports must pass their checks. Then `bayes_no_comparison`, `bayes_re_no_comparison`, `bayes_rs_no_comparison` and `bayes_gam_no_comparison` must run with a passed design check, print Stan's summary table and write no `bayesian_comparison.csv`. Last, Stan's posterior of each `bayes_ref_<family>` export is compared with the brms reference of the Bayesian suite for the same model (`../bayesian/reference_<family>.json`, model M1), within 2 × (4 MCSE + 0.01 SD), and that of the `bayes_gam_*` exports with the hand-written Stan programs of `../bayesian/reference_gam.json`, `reference_student_gam_units.json` and `reference_student_gam_nu.json`, by the same rule, for every coefficient (those of the smooths included) and hyperparameter. `Rscript check_export_bayes.R out <export> ...` checks only the exports named (`mutations` for the mutations, or the name of one of them, `references` for every reference). `Rscript check_export_bayes.R out long` runs only the long half: each `bayes_refmix_*` export, checked in the same way, then compared with its brms reference within 2 × (4 MCSE + 0.01 SD) (the references do not hold the correlations of random terms); run it with `LC_ALL=C.UTF-8` (non-ASCII levels). |
| `gen_data_slopes.R` | Writes the simulated data of the `bayes_rs_*` cases, `test/data/export_stan/slopes.tsv` and `few.tsv` (committed: run it only to change them). |
| `stan_store.R` | The stored results: key, fingerprint of the data, writing and reading of an entry. |
| `test_stan_store.R` | Checks of `stan_store.R`, without Stan: the fingerprint ignores differences in the last digits and detects a changed cell, a shifted column or a changed prior SD; an entry holds until its program, data or settings change. |
| `stan_store/` | The entries, one file per exported model (committed). |
| `run_export_r.sh` | Runs the Phonometrica and R halves, then the comparison with the stored Stan results; its header lists the options. |

The tolerances are the generated script's own, so the test validates the very
thresholds a user sees. The fixtures are chosen to be well identified: a case
where R does not converge (for example a random slope with no between-group
variance) tests R, not the exporter.

Cases that are there on purpose, because nothing else would catch them:

- `odd_names_and_reference_levels`: non-syntactic and non-ASCII column names,
  user-set reference levels.
- `odd_slope_numeric`, `odd_slope_categorical`: non-syntactic random-slope
  names, which glmmTMB cannot fit, so the script must alias them; a categorical
  variable used *only* as a random slope, whose level order is not in
  `Model::variable_info`.
- `gaussian_reml` (Subject codes such as 308 must stay strings) and
  `gaussian_nested` (`(1 | classroom:school)`).
- `student_fixed`, `student_mixed`: a Hz-scale response, which exercises the
  standardize-and-back-transform path.
- `gam_*`: models with smooth terms, fitted with `mgcv::gam()` (GCV, UBRE,
  REML, the extended families). `gam_by_factor` uses REML because under GCV the
  criterion is flat for one level on this dataset (see `test_gam.phon`, M4);
  `gam_negbin` and `gam_re_slopes` have smoothing parameters that are not
  identified (a straight line, a zero variance), which the script must report
  as `flat` rather than `CHECK`; `gam_odd_names` has non-syntactic names, which
  mgcv cannot read at all, so the script must alias every one of them.
  `gam_te` and `gam_te_by_factor` have tensor product smooths, with one
  smoothing parameter per margin (keyed `te(duration,age)#sp2` for the second);
  `gam_ti` a tensor product interaction `ti()` with s() main effects.
  `gam_difference` and `gam_difference_reference` have difference smooths
  (`vowel + s(duration) + s(duration, by=vowel)`), which the script must fit
  with an ordered copy of `vowel` (`vowel.ord`, reference level first) so that
  mgcv leaves out the same level; the second with a user-set reference level,
  a Poisson response and a random-effect smooth. `gam_difference_other_factors`
  is Wieling's (2018) m9.ord (a complete `s(x, by=Lang)` and difference smooths
  by `ENT` and `NLT`, each ordered by the script); `gam_binary_by` his m9.bin,
  with numeric 0/1 by-variables (smooths not centred, as mgcv's).
  `gam_random_smooth`, `gam_random_smooth_pair` and `gam_random_smooth_poisson`
  have random smooths, written `s(t, spk, bs = "fs", xt = "cr", k = 5)` (mgcv's
  default basis for `fs` is `tp`); the pair has the random difference smooths
  `s(t, spk, by = c.ord, ...)`, with the ordered copy of `c`. A random smooth has
  three smoothing parameters (`#sp2` and `#sp3` are the ridges of its straight
  lines, compared in increasing order: their order in mgcv depends on rounding).
  `gam_random_smooth_tp*` have thin plate random smooths, written
  `s(t, spk, bs = "fs", m = 1, k = 5)` (two smoothing parameters: the wiggliness
  and the random intercept), with a difference smooth, the pair, a
  between-speaker term (written as a bare `s(t, spk, bs=fs)`, the default
  version and k, 9: the script must write `m = 1`, mgcv's own default being
  `m = 2`) and AR(1) residuals. The
  `..._knots` cases have more than 2,000 distinct values of `t`: the script
  must read Phonometrica's 2,000 knots from `knots_m1_1.txt` and pass them to
  `gam()` (`knots = list(...)`), on a copy of `t` (`t_tp`) when `s(t)` is in
  the formula too, on `t` itself otherwise.
- `multi_model_rows_and_skip`: several models in one export, fitted on
  different rows (a column missing in some rows), with a factor level that
  only occurs in rows one model does not use (so its block must drop it), and
  a Bayesian model that goes to `fit_bayes.R` while `fit.R` holds the others, and a GAM
  next to glmmTMB models.
- `bayes_default` (a predictor far from zero, the year), `bayes_interaction` (`y ~ f * year`: a factor
  column nearly collinear with its interaction, which the QR coordinates of the Stan program absorb),
  `bayes_no_intercept`, `bayes_user_priors`
  (priors on `Intercept` by name, on `x` and on sigma), `bayes_offset` and `bayes_small` (ten rows,
  the base of the prior mutation): Bayesian Gaussian fixed-effects models, the exact case of the
  Stan export. `bayes_mixed_folder` has a frequentist model, a supported Bayesian model and one
  that was fitted on another table, which is listed with its reason.
- `bayes_binomial_text` (a binary response given as text; a Bayesian `fit()` takes no reference levels in
  the script API, so the levels are alphabetical and the level coded 1 is the reverse of the original 0/1
  column), `bayes_poisson_offset`, `bayes_negbin` and `bayes_negbin_prior` (θ prior set by the user),
  `bayes_beta` and `bayes_beta_prior` (φ prior set by the user), `bayes_student` (default prior of ν,
  Gamma(2, 0.1) on [2, 1000]) and `bayes_student_uniform` (ν uniform on [3, 60], half-normal prior on σ):
  the five other families on small datasets, where the priors and the skewness of the posterior matter.
  The SD of theta(NB) in `bayes_negbin` is exempted from the comparison (`EXEMPT_SD` in
  `check_export_bayes.R`, with the evidence): the posterior of theta has a heavy right tail on these 60
  counts, and 8,000 draws underestimate its SD (3.06, against 5.36 from 200,000 draws and 6.04 in
  Phonometrica). Its mean and bounds are still checked.
- `bayes_ref_<family>`: the model M1 of each brms reference of the Bayesian suite (one per family, the
  only models of these references without random effects), with the data and default priors of
  `test_<family>.phon`. `bayes_ref_binomial` (5,400 rows) is a binomial fit without weighted draws, whose
  bounds are mean ± 1.96 SD: its `fit_bayes.R` must say so above the table.
- `bayes_re_<case>` (step 3, random terms of one column): a random intercept in each family (`gaussian`,
  `binomial`, `poisson`, `negbin`, `beta`, `student`) on small simulated datasets with 6 to 20 groups;
  `crossed` (speakers crossed with items); `nested` and `nested_colon` (`(1 | school/classroom)` and
  `(1 | school) + (1 | classroom:school)`, with the classroom labels C1 to C4 reused in every school, so
  that the nested group is the pair of cells); `codes` (group codes `1`, `01` and `001`, distinct levels
  that `fit_bayes.R` must keep apart by reading the cells as text); `prior` (a half-normal prior of the SDs
  set by the user); `slope` (a single random slope without an intercept, `(0 + x | g)`, whose design
  column goes into `data.json`); `no_comparison` (crossed intercepts without the comparison).
  `bayes_re_gaussian` (6 groups) is the base of the mutation of the prior of an SD, `bayes_re_crossed`
  that of the moved observation.
- `bayes_rs_<case>` (step 4, random terms of several columns), on data with 24 speakers whose predictors
  `year` (near 1970) and `dur` (near 120 ms) are far from zero, so that the matrix T of the default priors
  matters: `(1 + year | g)` in the six families; `gaussian` holds five models with the same Stan program
  (`(1 + year | g)`, the same with `f * year` in the fixed part, which needs the matrix C too, two numeric
  slopes, a factor with a numeric slope, and their interaction, which has 10 variance and correlation
  parameters and the warning that goes with them); `raw` holds three models whose priors are on the effects
  as written: the slopes of a factor and slopes without an intercept (no T: the program samples the SDs and
  correlations of these effects), and an LKJ(2) prior set by the user; `prior` (a half-normal prior of the
  SDs set by the user); `raw_far` (counts, an LKJ(2) prior set by the user and the raw `year`). In a term
  with priors set by the user and a numeric slope that can be centered, the program samples the effects at
  the means of the predictors, as with the default priors, and adds the Jacobian that keeps the priors on
  the effects as written (in the SDs and correlations of the latter, `raw_far` was not sampled: of 16,000
  transitions, 2,580 diverged and 11,998 reached the maximum tree depth, with R-hat up to 2.66);
  `raw_two` (two numeric slopes, `year` and `dur`, both far from zero: counts with an LKJ(2) prior set by the
  user, and a Gaussian response with a half-normal prior of the SDs set by the user), the only exact reference of
  the engine for such a term, whose hyperparameters are too many for the grids of `test_raw_priors.phon`;
  `crossed` (a term with a slope and a
  random intercept); `odd_names` (names that need backticks, with accents); `no_comparison`; `few`
  (6 speakers), the base of the mutations of T and of the LKJ prior. The predictors of the
  model without T that has numeric slopes are near zero: nothing centers them, and Stan mixes badly when
  they are far from zero.
  `KNOWN_GAPS` (`check_export_bayes.R`) lists checks that are expected to fail because of a gap of the
  engine, not of the export, by export, model, parameter and summary, each with a limit: the coefficient that
  replaces the 0.10 posterior SD of the rule for this check. A listed check that fails the rule within its limit
  is printed as "known engine gap" with its numbers, one that passes the rule as "no longer failing, remove it
  from the list", and neither fails the run; one beyond its limit fails the run. The 63 entries (2026-12-23) fall
  into three groups: the bias of the Laplace approximation in Student t models with random effects (ν and σ too
  high, the SD of a slope too low); random slopes on few groups or with several correlated effects (mostly bounds
  of the SDs of random effects and of correlations); and the upper bound of the SD of one smooth of
  `bayes_gam_M_K` (83 binary observations) and of `bayes_gam_te_by`. No bound of a coefficient is listed, those
  of the smooths included.
  `gaussian` is sampled with 4,000 iterations per chain instead of 2,000 (`ITERATIONS` in
  `check_export_bayes.R`): its fourth model mixes slowly, and at 2,000 iterations R-hat is 1.0114 for two
  correlations, above the limit of 1.01 (1.0050 at 4,000). `PHON_STAN_ITER`, if set, overrides this setting.
- `bayes_gam_<case>` (step 5, smooth terms): `M_A` to `M_K`, the nine models of `reference_gam.json` with the
  data and default priors of `test_gam.phon` (one penalty, `bs=re`, a by-factor, `te()`; five families);
  `A_hz` and `student_nu` (four models, one table), the Student t references; `beta`, the sixth family,
  compared with Phonometrica only; `structures`, four Gaussian models (`ti()` with main effects, difference
  smooths, a numeric by-variable, random slopes `s(g, by=x, bs=re)`); `te_by` (a tensor product per level of a
  factor, on counts); `prior` (no intercept, an offset, a half-normal prior of the SDs set by the user);
  `odd_names` (names that mgcv cannot read, with accents, and a response given as text); `no_comparison`.
  `M_BIN` and `M_TE` are the base of the mutations. The export of a
  reloaded analysis is tested outside this folder, by the ctest `stan_export` (`tools/test_stan_export.cpp`,
  application build), since the statistics host cannot save an analysis.
- `bayes_gam_fs`, `bayes_gam_fs_poisson`, `bayes_gam_fs_cr` (random smooths, `s(t, speaker, bs=fs)`), each with a
  parametric term and an ordinary `s(t)`: the default version (thin plate basis, `m = 1`, `k = 9`) on a Gaussian
  response and the same with `k = 5` on counts, with 8 of the 16 speakers of `test/data/gam_fs_tp/traj.tsv` (528
  rows), and the cubic version (`xt=cr`, `k = 5`) on `test/data/gam_b15/traj.tsv` (8 speakers, 352 rows; with the first
  table, 218 of 8,000 transitions reached the maximum tree depth, and the two programs agreed as well). The
  coefficients of such a smooth have independent priors, each with the standard deviation of its own penalty.
  `bayes_gam_fs` and `bayes_gam_fs_cr` are the base of six mutations.
- `checks_fs_structures`, `checks_fs_knots`, `checks_fs_names`: random smooths by a factor (reference and difference
  smooths, on both bases) and with another order of the speakers, more than 2,000 distinct values of `t` (the script
  must pass Phonometrica's knots to mgcv, from `knots_m1_1.txt`), and names that mgcv cannot read. Only the checks of
  `fit_bayes.R` run on these exports (syntax, design, penalties): their programs have the same blocks as the
  sampled ones, and they have no entry in the store.
- `bayes_no_comparison` (option `comparison` false: no `bayesian_estimates.csv`, `fit_bayes.R` prints
  Stan's own summaries) and `bayes_stale` (the same export written over one with the comparison:
  `bayesian_estimates.csv` and `bayesian_comparison.csv` must go).
