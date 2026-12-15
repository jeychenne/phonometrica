# test/data/gam_fs_tp

Data of `test/statistics/frequentist/test_gam_fs_tp.phon` (thin plate random smooths `s(x, g, bs=fs, m=1)`, fix batch
13d) and of six cases of `test/statistics/export_r/test_export_r.phon`.

**Every file in this folder is simulated.** None contains real speech data, and none contains data of the authors of
the GAM tutorials (Wieling 2018; Sóskuthy 2021): the trajectories are generated in the manner of Sóskuthy's (2021)
simulations, with variable names of our own.

| File | Written by | Seed | What it is |
|---|---|---|---|
| `traj.tsv` | `test/statistics/frequentist/gen_reference_gam_fs_tp.R` | `set.seed(31613)` | 16 speakers (`spk`) in two groups (`grp`: G1, G2, between speakers, no effect) × 2 conditions (`c`: A, B, within speakers) × 3 repetitions × 11 points of normalised time `t` (n = 1056). The linear predictor is sin(2πt) + 0.3·[c = B]·t² plus, for each speaker, a random intercept, slope and wiggle (N(0, 1), N(0, 1), N(0, 0.6²)·sin(2πt + φ)). Responses: `y` (Gaussian noise of SD 0.5), `y1000` (= 1000 × `y`), `y_ar` (AR(1) errors with ρ = 0.6 within each trajectory, SD 0.5; `start` marks the first point of a trajectory), `cnt` (Poisson, log link, 0.5 + 0.4 η), `bin` (Bernoulli, logit link). `t_rev` = 1 − t and `t_ms` = 250 t + 40: the same time axis reversed, and rescaled and shifted |
| `traj_shuffled.tsv` | the same script | (the same draws) | the rows of `traj.tsv` in another order |
| `pred_traj.tsv` | the same script | (rows of `traj.tsv`) | rows of new data at which predictions are compared with mgcv's: every 41st row of `traj.tsv`, and three rows of a speaker not in the data (`s99`) |
| `dense.tsv` | the same script | (the same stream) | 12 speakers × 250 observations at random times `t` (uniform, rounded to 1e-6: 3,000 distinct values, more than mgcv's 2,000 knots of a thin plate basis); `y` = sin(2πt) + speaker intercept, slope and wiggle + N(0, 0.5²) |
| `pred_dense.tsv` | the same script | (no random draws) | seven rows of new data for `dense.tsv`, two of them for a speaker not in the data |

Regenerate the files (and `reference_gam_fs_tp.json`) from `test/statistics/frequentist/` with

    LC_ALL=C Rscript --vanilla gen_reference_gam_fs_tp.R

(R 4.5.0, mgcv 1.9-3, jsonlite).
