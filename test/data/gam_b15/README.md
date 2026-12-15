# test/data/gam_b15

Data of `test/statistics/frequentist/test_gam_b15.phon` (fix batch 15 of the GAM audit: AR(1) series whose rows are
not contiguous, A4-F6; the rank of the test of a random-effect smooth, A4-F10; labels, very small p-values, messages
and notes, A4-F11; scaled residuals of AR(1) GAMs and the dispersion test of Poisson GAMs, the audit's notes for A8).

**Every file in this folder is simulated.** None contains real speech data.

| File | Written by | Seed | What it is |
|---|---|---|---|
| `ar_sorted.tsv` | `test/statistics/frequentist/gen_reference_gam_b15.R` | `set.seed(15201)` | 40 trajectories (`token` t01..t40; `cond` a for even, b for odd tokens) × 12 points (`pt`; `time` = (pt − 1)/11), n = 480. f1 = 600 + 40·[cond = b] + 120 sin(π time) + AR(1) noise, ρ = 0.6, marginal SD 25; rows sorted by token and point |
| `ar_shuffled.tsv` | the same script | `set.seed(15202)` | the rows of `ar_sorted.tsv` in a random order |
| `re_slope.tsv` | the same script | `set.seed(15203)` | 12 groups (`g`), 360 rows; `dur` uniform on [50, 250], `x` uniform on [0, 1]. y = 500 + 0.3 dur + group intercept (N(0, 30²)) + group slope in dur (N(0, 0.15²)) + 80 sin(πx) + N(0, 20²) |
| `re_p.tsv` | the same script | `set.seed(15204)` | 20 groups (`g`) with 3 to 25 rows each; `x` uniform on [−1, 1], `dur` N(0, 1). y = 500 + 30x + group intercept (N(0, 40²)) + group slope in dur (N(0, 22²)) + N(0, 20²) |
| `pois.tsv` | the same script | `set.seed(15205)` | 200 rows; `x1`, `x2`, `x3` uniform on [0, 1]; y ~ Poisson(exp(0.5 + 2 sin(2π x1) + 1.5 x2²)) |
| `traj.tsv` | the same script | `set.seed(15206)` | 8 speakers (`spk`) × 2 conditions (`c`: A, B) × 2 tokens × 11 points of `t` in [0, 1], n = 352. y = sin(2πt) + 0.3·[c = B]·t + speaker intercept (N(0, 0.5²)) + speaker slope in t (N(0, 0.5²)) + N(0, 0.3²); `z` uniform on [0, 10] (no effect) |
| `traj_new.tsv` | the same script | (no random draws) | four rows of new data, two of them with a level C of `c` that is not in `traj.tsv` |
| `small.tsv` | the same script | `set.seed(15207)` | 12 rows (`x`, `z` uniform on [0, 1]; y = sin(3x) + N(0, 0.1²)): more coefficients than observations for `s(x, k=10) + s(z, k=10)` |

Regenerate the files (and `reference_gam_b15.json`) from `test/statistics/frequentist/` with

    LC_ALL=C Rscript --vanilla gen_reference_gam_b15.R
