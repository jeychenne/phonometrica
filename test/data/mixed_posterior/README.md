# test/data/mixed_posterior

Data of `test/statistics/bayesian/test_mixed_posterior.phon` (fix batch 18: the posterior of the hyperparameters of
Bayesian mixed models, with the fixed effects integrated out; audit A5a-F3). The references,
`test/statistics/bayesian/reference_mixed_posterior.json`, are exact computations (closed forms, quadrature,
maximisation) written by the same script.

**Every file in this folder is simulated.**

| File | Seed | What it is |
|---|---|---|
| `g6_between.tsv` | 1801 | 6 speakers (`g`) × 5; `x` standard normal; three between-speaker predictors `w1`–`w3` (standard normal per speaker); `y` = 500 + 30x + 10(w1 + w2 + w3) + speaker N(0, 40²) + N(0, 25²) |
| `g6_far.tsv` | 1802 | 6 × 5; `x` ~ N(50, 10²); `y` = 500 + 3(x − 50) + speaker N(0, 40²) + N(0, 25²); also `x_k` = x / 1000, `x_c` = x − 50, `y_k` = y / 1000 |
| `g12_between.tsv` | 1803 | 12 × 4, two between-speaker predictors, as above |
| `g40.tsv` | 1804 | 40 × 10, one between-speaker predictor |
| `g10_zero.tsv` | 1806 | 10 × 6, no speaker variance |
| `crossed.tsv` | 1805 | 8 speakers crossed with 6 items (`item`), one observation each; speaker N(0, 30²), item N(0, 20²) |
| `bin_g10.tsv` | 1811 | 10 × 8 Bernoulli `y`, logit 0.3 + 0.8x + speaker N(0, 1); also `x_k` = 1000x + 500 |
| `pois_g12.tsv` | 1812 | 12 × 6 Poisson counts, log 0.2 + 0.4x + speaker N(0, 0.6²) |
| `nb_g10.tsv` | 1813 | 10 × 10 negative binomial counts (θ = 2), log 1 + 0.4x + speaker N(0, 0.5²) |

Regenerate the files and the references from `test/statistics/bayesian/` with

    LC_ALL=C Rscript --vanilla gen_reference_mixed_posterior.R

(R 4.5.0, base R and jsonlite; about 17 minutes on one core, most of it the quadrature of the negative binomial
model; peak memory under 200 MB).
