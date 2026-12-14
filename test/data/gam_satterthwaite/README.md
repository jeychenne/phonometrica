# test/data/gam_satterthwaite

Data of `test/statistics/frequentist/test_gam_satterthwaite.phon` (fix batch 14: Satterthwaite's degrees of freedom
of the parametric terms of Gaussian GAMs fitted by REML with a random term, audit A4-F12; REML as the default
smoothing criterion, A4-F4; `fit_method`, A4-F8; ρ in AIC and BIC, A4-F9) and of the save-and-reload cases of the
`posthoc` ctest (`tools/test_posthoc.cpp`).

**Every file in this folder is simulated.** None contains real speech data.

| File | Written by | Seed | What it is |
|---|---|---|---|
| `re6.tsv` | `test/statistics/frequentist/gen_reference_gam_satterthwaite.R` | `set.seed(14001)` | 6 speakers (`speaker`) × 50 tokens (n = 300, balanced); `grp` (g1, g2) varies between speakers, 3 and 3; `vowel` (a, i, u, in turn) and `x` (N(0, 1)) within speakers. y = 500 + 20·[vowel = i] − 15·[vowel = u] + 10·x + speaker intercept (N(0, 50²)) + noise (N(0, 40²)); `grp` has no effect |
| `slope8.tsv` | the same script | `set.seed(14002)` | 8 speakers with 25 to 46 tokens each (unbalanced; the counts are drawn first); `grp` between speakers (4 and 4), `x` (N(2, 1)) within. y = 500 + 10·x + speaker intercept (N(0, 50²)) + speaker slope in x (N(0, 8²)), uncorrelated, + noise (N(0, 40²)) |
| `traj.tsv` | the same script | `set.seed(14003)` | 10 speakers (5 per group, `grp` A, B) × 4 trajectories (`token`) × 11 points of normalized time `t` (n = 440). y = sin(2πt) + speaker intercept (N(0, 1)) + speaker slope in t (N(0, 1)) + 0.7·N(0, 1)·sin(2πt + φ) with φ uniform on [0, 2π) per speaker + noise (N(0, 0.5²)); `grp` has no effect. `y_milli` = 1000 × `y` (the same response in another unit) |
| `pred_re6_between.tsv`, `pred_re6.tsv`, `pred_slope8.tsv` | the same script | (no random draws) | one row of new data each, for the population prediction whose interval is compared with lmerTest's `contest1D` (the speaker is that of the first row of the data, left out with `re_smooths = "none"`; `y` is a placeholder) |
| `traj_shuffled.tsv` | the same script | (the next draw after `traj.tsv`) | the rows of `traj.tsv` in a random order |

Regenerate the files (and `reference_gam_satterthwaite.json`) from `test/statistics/frequentist/` with

    LC_ALL=C Rscript --vanilla gen_reference_gam_satterthwaite.R

(R 4.5.0; lme4 1.1-38, lmerTest 3.1-3, emmeans 1.10.7, mgcv 1.9-3, jsonlite).
