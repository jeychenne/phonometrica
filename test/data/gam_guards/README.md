# test/data/gam_guards

Data of `test/statistics/frequentist/test_gam_guards.phon` (regression tests of the GAM fixes of audit A4: difference
smooths, numeric by-variables, aliased smooths, Student-t GAMs in any unit, separated and constant responses,
smoothing parameters on a bound) and of two cases of `test/statistics/export_r/test_export_r.phon`.

**Every file in this folder is simulated.** None contains real speech data, and none contains data of the authors of
the GAM tutorials whose models are tested here (Wieling 2018; Sóskuthy 2017, 2021): only the structure and the
variable names of `tutorial_models.tsv` follow Wieling's (2018) models.

| Files | Written by | Seed | What they are |
|---|---|---|---|
| `diff2.tsv`, `diff3.tsv`, `diff3_spk.tsv`, `diff3_pois.tsv`, `diff3_pois_spk.tsv` | `test/statistics/frequentist/gen_reference_gam_guards.R` | `set.seed(13)` | a curve over x per level of a factor g (2 or 3 levels), with a speaker effect in `*_spk`; Gaussian (`y`) or Poisson responses |
| `pred_D1.tsv` … `pred_D9.tsv` | the same script | (no random draws) | the grids of x and levels at which the predictions of models D1–D9 are compared with mgcv's |
| `edge.tsv` | the same script | `set.seed(21)` | the design of the audit's `check_edge.R` (x, z, factor g with three levels, `y = 1500 + 100 sin(2πx) + 40·[g = b] + 60x·[g = c] + N(0, 30²)`, n = 300: the same draws as there), with columns added by this script: a factor h, a grouping factor `nospk` without effect, `inspan` (a cubic regression spline with the knots of `s(x)`, no noise) and `inspan_noisy` (the same with noise of SD 0.001) |
| `tutorial_models.tsv`, `pred_tutorial_models.tsv` | the same script | `set.seed(2018)` | trajectories over normalised time x for two languages (`Lang`) and two conditions (`Tenth`), 16 speakers, n = 800, with the factors `ENT`, `NLT` and the 0/1 variables `isT`, `isENT`, `isNLT` of Wieling's (2018) models, a continuous by-variable z with response `yz`, a constant `c2`; and the grid of their predictions |
| `student_units.tsv` | the audit's `audit/repro/A4/make_data.R` (paper folder), file `F2_data.tsv`, copied unchanged | `set.seed(11)` | a centre-of-gravity-like trajectory (60 tokens × 11 points, heavy-tailed noise: Student t with 3 df), the same response in Hz, kHz, Hz × 10 and Hz × 100, and with a speaker effect of SD 700 Hz |
| `separation.tsv` | the same audit script, file `F3_data.tsv`, copied unchanged | `set.seed(103)` | binary responses that x separates (`sep`), that are constant (`one`), counts that are all zero (`zero`), and an ordinary binary response (`ok`) |

Regenerate the files written by `gen_reference_gam_guards.R` (and `reference_gam_guards.json`) from
`test/statistics/frequentist/` with `LC_ALL=C Rscript --vanilla gen_reference_gam_guards.R` (R with mgcv and
jsonlite).
