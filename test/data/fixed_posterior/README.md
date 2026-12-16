# test/data/fixed_posterior

Data of `test/statistics/bayesian/test_fixed_posterior.phon` (Bayesian models without random effects, and the priors of
NB θ and beta φ, fix batch 17). The references, `test/statistics/bayesian/reference_fixed_posterior.json`, are exact
computations (quadrature and maximisation) written by the same script.

**Every file in this folder is simulated.**

| File | Seed | What it is |
|---|---|---|
| `gauss_n10.tsv`, `gauss_n20.tsv`, `gauss_n200.tsv` | 301, 302, 303 | `x`, `z` standard normal; `y` = 500 + 30x − 10z + N(0, 40²) |
| `levels.tsv` | 17101 | 15 rows, factor `f` (a, b, c, 5 rows each), `x` standard normal; `y` = 800, 850 or 900 + 20x + N(0, 60²) |
| `bin_n200.tsv`, `bin_n25.tsv` | 311, 312 | Bernoulli `y`, logit link, `x` standard normal |
| `bin_nearsep.tsv` | 313 | 24 rows, `x` around −1 and +1, `y` separated by `x` but for two observations |
| `bin_sep.tsv` | (no random draws) | 24 rows, `y` completely separated by `x` (−2 to −0.2: 0; 0.2 to 2: 1) |
| `pois_n30.tsv`, `pois_n300.tsv` | 314, 315 | Poisson `y`, log link (25 zeros of 30 in the first) |
| `pois_zeros.tsv` | 17202 | 24 rows, `x` = 0 (12 Poisson counts, mean 2) or 1 (12 zeros) |
| `nb_n60.tsv` | 401 | negative binomial `y` (θ = 2), log link, 60 rows |
| `beta_n40.tsv` | 402 | beta `y` (φ = 8), logit link, 40 rows |
| `nb_g10.tsv`, `beta_g10.tsv` | 415, 416 | the same families with 10 speakers (`g`) × 10 and × 8, random intercept SD 0.5 |

Regenerate the files and the references from `test/statistics/bayesian/` with

    LC_ALL=C Rscript --vanilla gen_reference_fixed_posterior.R

(R 4.5.0, base R and jsonlite; about 30 seconds).
