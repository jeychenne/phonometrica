# test/data/gam_fs

Data of `test/statistics/frequentist/test_gam_fs.phon` (random smooths `s(x, g, bs=fs)`, fix batch 13b) and of three
cases of `test/statistics/export_r/test_export_r.phon`.

**Every file in this folder is simulated.** None contains real speech data, and none contains data of the authors of
the GAM tutorials whose models are tested (Wieling 2018; Sóskuthy 2021): the trajectories are generated in the manner
of Sóskuthy's (2021) simulations, with variable names of our own.

| File | Written by | Seed | What it is |
|---|---|---|---|
| `traj.tsv` | `test/statistics/frequentist/gen_reference_gam_fs.R` | `set.seed(1313)` | 20 speakers (`spk`) × 2 conditions (`c`: A, B) × 3 repetitions × 11 points of normalised time `t` (n = 1320), 6 words (`w`). The linear predictor is sin(2πt) + 0.3·[c = B]·t² plus, for each speaker, a random intercept, slope and wiggle (N(0, 1), N(0, 1), 0.5·sin(2πt + φ)) and for each word a random intercept and cosine curve. Responses: `y` (Gaussian noise of SD 0.5), `y_ar` (AR(1) errors with ρ = 0.6 within each trajectory, SD 0.5; `start` marks the first point of a trajectory), `cnt` (Poisson, log link), `bin` (Bernoulli, logit link), `hz` (500 + 100 × (η + 0.4 × Student t with 3 df)) and `hz10` (= 10 × `hz`) |
| `pred_traj.tsv` | the same script | (rows of `traj.tsv`) | rows of new data at which predictions are compared with mgcv's: every 53rd row of `traj.tsv`, and three rows of a speaker not in the data (`s99`) |
| `grid_emm.tsv` | the same script | (no random draws) | the reference grid of marginal means of `c`: t = 0.5 (the mean of t) for each level |

Regenerate the files (and `reference_gam_fs.json`) from `test/statistics/frequentist/` with

    LC_ALL=C Rscript --vanilla gen_reference_gam_fs.R

(R 4.5.0, mgcv 1.9-3, jsonlite).
