# test/data/prior_defaults

Data of `test/statistics/bayesian/test_prior_defaults.phon` (default priors of Bayesian fits, fix batch 16). The test
needs no reference values: it fits the same data in several parameterisations (a predictor shifted, or in another unit)
and checks that the fits agree.

**Every file in this folder is simulated.**

| File | Written by | Seed | What it is |
|---|---|---|---|
| `main.tsv` | `test/statistics/bayesian/gen_data_prior_defaults.R` | `set.seed(16101)` | 12 speakers (`g`) × 10 tokens (n = 120). `x` is a year of birth (1940–2000, far from 0); `xc` = x − 1970 (shifted), `xk` = 1000 x and `xck` = 1000 xc (another unit), `x0` = x minus its mean (to rounding). `z` is uniform on [0, 1]; `zc` = z − 0.5, `zk` = 1000 z. `f` is a factor with levels a, b, c. Responses: `y` (Gaussian, with a speaker intercept and slope on x, an x:f interaction and a sine of z), `ykhz` (= y / 1000), `v` (Bernoulli, logit link, speaker intercept) and `cnt` (Poisson, log link) |
| `newdata.tsv` | the same script | (no random draws) | the points at which predictions are compared: x ∈ {1940, 1970, 1985.5, 2000} × f ∈ {a, b, c}, z = 0.3, with the shifted, rescaled and centred columns |

Regenerate the files from `test/statistics/bayesian/` with

    LC_ALL=C Rscript --vanilla gen_data_prior_defaults.R

(R 4.5.0, base R only).
