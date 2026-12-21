# Export to R — self-test

`export_r()` (phon/analysis/export_r.cpp) writes a folder with the data, an R
script that refits each exported model, and Phonometrica's estimates. This test
runs the generated scripts in R and fails if R disagrees with Phonometrica.
It is the inverse of `../frequentist/`, which generates R references and
compares inward.

```
test/statistics/export_r/run_export_r.sh path/to/phon_stats
test/statistics/export_r/run_export_r.sh --bayes path/to/phon_stats   # also the Stan half
```

Requires R with glmmTMB (>= 1.1.8) and mgcv (>= 1.9); the Stan half (`--bayes`) also needs rstan
(>= 2.32), posterior and jsonlite, compiles a Stan program per export and takes several minutes:
run it alone, under a memory cap. Exports go to `out/` (git-ignored, recreated on each run).

| File | Role |
|---|---|
| `test_export_r.phon` | Fits one model per case and exports it to `out/<case>/`, including formulas without an intercept or without their lower-order terms (factors are coded as in R). Exports Bayesian fixed-effects models of the six families to Stan (`bayes_*`: files written, priors stated, structures not covered yet refused with their reason, frequentist files unchanged by a Bayesian model in the same export), and checks that a rank-deficient formula is refused by `fit()`. |
| `check_export.R` | Runs one `fit.R` as a user would and fails unless every comparison row, for every model, is `ok` (or `flat`, an unidentified GAM smoothing parameter) and every R fit converged. |
| `check_export_bayes.R` | Runs every `fit_bayes.R` as a user would (chains in sequence) and fails unless the design check passed, no transition diverged, at most 1% of the transitions reached the maximum tree depth, R-hat ≤ 1.01 and Stan agrees with Phonometrica within the tolerance of the family: Monte Carlo error for Gaussian models, whose fixed-effects posterior is exact (4 MCSE + 0.01 posterior SD on the mean, SD and quantiles); for the five other families, which Phonometrica approximates, the tolerance of the Bayesian suite for their fixed-effects model (`test_<family>.phon`, `default_tolerance()` of `lib/bayes_assert.phon`) plus 4 MCSE (stated in the header of the script). Then four mutations on copies of exports: a shifted column of `X` and a reversed binary response must fail the design check, a prior SD divided by 10 on ten observations and a prior of θ moved to Gamma(50, 50) on 60 negative binomial counts must fail the comparison. Then `bayes_no_comparison` must run with a passed design check, print Stan's summary table and write no `bayesian_comparison.csv`. Last, Stan's posterior of each `bayes_ref_<family>` export is compared with the brms reference of the Bayesian suite for the same model (`../bayesian/reference_<family>.json`, model M1), within 2 × (4 MCSE + 0.01 SD). `Rscript check_export_bayes.R out <export> ...` checks only the exports named (`mutations` for the mutations, `references` for every reference). |
| `run_export_r.sh` | Runs the Phonometrica and R halves; with `--bayes`, the Stan half too. |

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
  with a random intercept, which is listed with its reason.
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
- `bayes_no_comparison` (option `comparison` false: no `bayesian_estimates.csv`, `fit_bayes.R` prints
  Stan's own summaries) and `bayes_stale` (the same export written over one with the comparison:
  `bayesian_estimates.csv` and `bayesian_comparison.csv` must go).
